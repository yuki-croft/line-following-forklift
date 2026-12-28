// 블루투스 COM 포트(또는 시험용 TCP) 연결. 읽기 스레드와 쓰기 스레드를 따로 둔다.
// 쓰기 스레드가 200ms마다 허가 신호('V')를 보내므로 창이 뒤로 가거나 최소화돼도 허가가 끊기지 않는다.
// 다만 화면 스레드가 1초 넘게 멈추면(비상 정지 버튼이 안 눌리는 상태) 'V' 대신 'K'를 보내 지게차를 세운다.
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO.Ports;
using System.Management;
using System.Net.Sockets;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using Microsoft.Win32;

namespace ForkliftPc
{
    static class Clock
    {
        static readonly Stopwatch watch = Stopwatch.StartNew();
        public static long Ms { get { return watch.ElapsedMilliseconds; } }
    }

    abstract class Link
    {
        public const int HeartbeatMs = 200;
        public const int UiFreezeMs = 1000;

        public readonly ConcurrentQueue<string> Lines = new ConcurrentQueue<string>();
        /// <summary>화면 쪽 판단: 허가('V')를 보내도 되는지. false면 'K'.</summary>
        public volatile bool Permit;
        volatile string failure;          // null = 열려 있음
        volatile bool closing;
        long uiAliveAt = Clock.Ms;
        int wantSnapshot, wantIr;
        long sentHeartbeats, sentPermits;
        readonly BlockingCollection<string> outgoing = new BlockingCollection<string>();
        Thread reader, writer;

        /// <summary>읽기 스레드·쓰기 스레드가 오류로 끝났으면 그 이유, 아니면 null.</summary>
        public string Failure { get { return failure; } }
        public long SentHeartbeats { get { return Interlocked.Read(ref sentHeartbeats); } }
        public long SentPermits { get { return Interlocked.Read(ref sentPermits); } }

        protected abstract int ReadBytes(byte[] buffer);       // 0 = 이번에는 없음
        protected abstract void WriteBytes(byte[] data);
        protected abstract void CloseTransport();

        public void Start()
        {
            reader = new Thread(ReadLoop);
            reader.IsBackground = true;
            reader.Name = "forklift-read";
            reader.Start();
            writer = new Thread(WriteLoop);
            writer.IsBackground = true;
            writer.Name = "forklift-write";
            writer.Priority = ThreadPriority.AboveNormal;
            writer.Start();
        }

        public void MarkUiAlive(long now) { Interlocked.Exchange(ref uiAliveAt, now); }
        public void RequestSnapshot() { Interlocked.Exchange(ref wantSnapshot, 1); }
        public void RequestIr() { Interlocked.Exchange(ref wantIr, 1); }

        public void Send(string text)
        {
            if (closing || failure != null) return;
            try { outgoing.Add(text); } catch (InvalidOperationException) { }
        }

        /// <summary>닫기는 블루투스 드라이버가 오래 붙잡을 수 있어서 별도 스레드에서 한다.</summary>
        public void Close()
        {
            if (closing) return;
            closing = true;
            Thread closer = new Thread(delegate ()
            {
                try { CloseTransport(); } catch (Exception) { }
            });
            closer.IsBackground = true;
            closer.Start();
        }

        void Fail(string reason)
        {
            if (closing) return;
            if (failure == null) failure = reason;
            closing = true;
            try { CloseTransport(); } catch (Exception) { }
        }

        void ReadLoop()
        {
            byte[] buffer = new byte[256];
            LineAssembler assembler = new LineAssembler();
            List<string> lines = new List<string>();
            while (!closing)
            {
                int count;
                try { count = ReadBytes(buffer); }
                catch (Exception e)
                {
                    Fail("수신 오류: " + e.Message);
                    return;
                }
                if (count < 0)
                {
                    Fail("상대가 연결을 끊었습니다.");
                    return;
                }
                if (count == 0) continue;
                lines.Clear();
                assembler.Feed(buffer, count, lines);
                foreach (string line in lines) Lines.Enqueue(line);
            }
        }

        void WriteLoop()
        {
            long nextBeat = Clock.Ms;
            while (!closing)
            {
                long now = Clock.Ms;
                int wait = (int)Math.Max(0, Math.Min(HeartbeatMs, nextBeat - now));
                string item;
                bool hasItem;
                try { hasItem = outgoing.TryTake(out item, wait); }
                catch (Exception) { return; }
                if (closing) return;
                if (hasItem)
                {
                    if (!Write(item)) return;
                    continue;
                }
                now = Clock.Ms;
                if (now < nextBeat) continue;
                bool uiAlive = now - Interlocked.Read(ref uiAliveAt) < UiFreezeMs;
                bool permit = Permit && uiAlive;
                StringBuilder beat = new StringBuilder(3);
                beat.Append(permit ? 'V' : 'K');
                if (Interlocked.Exchange(ref wantSnapshot, 0) == 1) beat.Append('R');
                if (Interlocked.Exchange(ref wantIr, 0) == 1) beat.Append('I');
                if (!Write(beat.ToString())) return;
                Interlocked.Increment(ref sentHeartbeats);
                if (permit) Interlocked.Increment(ref sentPermits);
                nextBeat += HeartbeatMs;
                if (nextBeat <= now) nextBeat = now + HeartbeatMs;
            }
        }

        bool Write(string text)
        {
            try
            {
                WriteBytes(Encoding.ASCII.GetBytes(text));
                return true;
            }
            catch (Exception e)
            {
                Fail("송신 오류: " + e.Message);
                return false;
            }
        }
    }

    sealed class SerialLink : Link
    {
        readonly SerialPort port;

        /// <summary>블루투스 SPP 포트는 여는 데 몇 초 걸릴 수 있다. 화면 스레드에서 부르지 않는다.</summary>
        public SerialLink(string portName)
        {
            port = new SerialPort(portName, 9600, Parity.None, 8, StopBits.One);
            port.Handshake = Handshake.None;
            port.DtrEnable = false;
            port.RtsEnable = false;
            port.ReadTimeout = 100;
            port.WriteTimeout = 1000;
            port.ReadBufferSize = 4096;
            port.WriteBufferSize = 2048;
            port.Open();
            port.DiscardInBuffer();
        }

        protected override int ReadBytes(byte[] buffer)
        {
            try { return port.Read(buffer, 0, buffer.Length); }
            catch (TimeoutException) { return 0; }
        }

        protected override void WriteBytes(byte[] data) { port.Write(data, 0, data.Length); }

        protected override void CloseTransport()
        {
            try { port.Close(); } catch (Exception) { }
        }
    }

    /// <summary>시험용: 가짜 지게차(FakeForklift)에 TCP로 붙는다.</summary>
    sealed class TcpLink : Link
    {
        readonly Socket socket;

        public TcpLink(string host, int port)
        {
            socket = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
            socket.NoDelay = true;
            socket.Connect(host, port);
        }

        protected override int ReadBytes(byte[] buffer)
        {
            if (!socket.Poll(100000, SelectMode.SelectRead)) return 0;
            int count = socket.Receive(buffer);
            return count == 0 ? -1 : count;
        }

        protected override void WriteBytes(byte[] data) { socket.Send(data); }

        protected override void CloseTransport()
        {
            try { socket.Shutdown(SocketShutdown.Both); } catch (Exception) { }
            socket.Close();
        }
    }

}
