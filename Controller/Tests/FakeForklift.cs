// 시험용 가짜 지게차. Forklift의 블루투스 규칙을 흉내 낸다(TCP로 대신 받는다).
//  - 'V'/'K'/'R'을 받은 뒤 110ms 동안만, 마지막 수신 바이트 뒤 8ms가 지난 때만 송신 (약 1바이트/ms)
//  - 'V' 0.6초 끊기면 허가 없음 → 주행 중이면 비상 B
//  - '@H'에서 바로 정지, '@Hxx\n' 완성 시 "STOPPED xx"
//  - 보고는 펌웨어처럼 종류별 표시(같은 종류는 하나로 합쳐짐), 펌웨어와 같은 순서로 나감
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Threading;

namespace ForkliftPc.Test
{
    sealed partial class FakeForklift
    {
        public const long PermitTimeoutMs = 600, ReplyWindowMs = 110, GapTimeoutMs = 40, RxQuietMs = 8;
        public long StageMs = 1200;

        enum Report
        {
            Ack, Emergency, StopPending, StopCause, Link, Notice, LinkDetail, Recovery,
            Occupancy, Job, Selection, Ready, Zone, Status, Line, FrontIr, Count
        }

        static readonly string[] Moving = { "TO LOAD", "APPROACH", "LIFT UP", "REVERSE", "TO UNLOAD", "UNLOAD", "RETURN" };

        readonly object gate = new object();
        readonly Stopwatch clock = Stopwatch.StartNew();
        readonly TcpListener listener;
        Socket client;
        Thread thread;
        volatile bool running;

        // 지게차 상태 (테스트에서 읽는다; gate 잠금 안에서 바뀐다)
        public string State = "INIT";
        public string Previous = "";
        public char Reason;
        public int EmergencyId, Cause;
        public bool StopRequested, HeardPermit, ManualRecovery;
        public int SelLoad = -1, SelUnload = -1;
        public bool JobActive;
        public int JobLoad, JobUnload, Zone;
        public int LoadMask = 0x3F, UnloadMask = 0;
        public bool RequiresCheck;
        public int JobId = 0x1234;
        public int LowerBytes, PermitBytes, KillBytes, SnapshotBytes, IrBytes;
        public int StopFrames, StopPrefixes, ResumeFrames, CheckFrames, BadFrames;
        public bool Silent;
        public readonly List<string> Events = new List<string>();

        long lastPermit = -10000, lastPhone = -10000, lastPhoneByte = -10000, replyStart = -10000;
        bool phoneHeard, replyScheduled, linkWasFresh, readyWas;
        long stageStart, lastLinkReport, lastLineReport, nextTxAt;
        bool[] pending = new bool[(int)Report.Count];
        string ack = "", notice = "";
        bool ackIsStop;
        int resumeId = -1, resumeIncident = -1;
        char resumeKind;
        bool resumeAccepted;
        // 프레임 읽기
        bool frameReading;
        readonly StringBuilder frame = new StringBuilder();
        long frameLastByte;

        public FakeForklift(int port)
        {
            listener = new TcpListener(IPAddress.Loopback, port);
        }

        long Now { get { return clock.ElapsedMilliseconds; } }

        public void Start()
        {
            listener.Start();
            running = true;
            thread = new Thread(Run);
            thread.IsBackground = true;
            thread.Name = "fake-forklift";
            thread.Start();
        }

        public void Stop()
        {
            running = false;
            try { listener.Stop(); } catch (Exception) { }
            DropClient();
        }

        /// <summary>연결을 끊는다(블루투스가 끊긴 것처럼).</summary>
        public void DropClient()
        {
            Socket current = client;
            client = null;
            if (current == null) return;
            try { current.Shutdown(SocketShutdown.Both); } catch (Exception) { }
            try { current.Close(); } catch (Exception) { }
        }

        public bool HasClient { get { return client != null; } }

        void Log(string text)
        {
            lock (Events) Events.Add(Now.ToString("000000", CultureInfo.InvariantCulture) + " " + text);
            if (Program.Verbose) Console.WriteLine("[가짜] " + text);
        }

        void Run()
        {
            byte[] buffer = new byte[256];
            while (running)
            {
                if (client == null)
                {
                    try
                    {
                        if (listener.Pending())
                        {
                            client = listener.AcceptSocket();
                            client.NoDelay = true;
                            Log("연결 받음");
                        }
                    }
                    catch (Exception) { }
                    Thread.Sleep(5);
                    lock (gate) Service();
                    continue;
                }
                Socket socket = client;
                try
                {
                    if (socket != null && socket.Poll(1000, SelectMode.SelectRead))
                    {
                        int count = socket.Receive(buffer);
                        if (count == 0) { Log("상대가 끊음"); DropClient(); continue; }
                        lock (gate) for (int i = 0; i < count; i++) Accept((char)buffer[i]);
                    }
                    lock (gate)
                    {
                        Service();
                        Transmit(socket);
                    }
                }
                catch (Exception e)
                {
                    Log("소켓 오류: " + e.Message);
                    DropClient();
                }
            }
        }

    }
}
