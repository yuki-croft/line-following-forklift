// 시험 프로그램.
//   ForkliftPcTest.exe            : 가짜 지게차와 Controller/Link를 이어 자동 시험
//   ForkliftPcTest.exe --fake 5555: 가짜 지게차만 켜 둔다 (ForkliftPc.exe --sim 으로 화면 시험)
using System;
using System.Collections.Generic;
using System.Threading;

namespace ForkliftPc.Test
{
    static class Program
    {
        public static bool Verbose;
        static int failures, passes;
        static Controller ctl;
        static FakeForklift fake;
        static bool ticking = true;

        static int Main(string[] args)
        {
            Console.OutputEncoding = System.Text.Encoding.UTF8;
            if (args.Length > 0 && args[0] == "--fake")
            {
                int port = 5555;
                if (args.Length > 1 && (!int.TryParse(args[1], out port) || port < 1 || port > 65535))
                {
                    Console.Error.WriteLine("포트는 1~65535 사이의 정수여야 합니다.");
                    return 2;
                }
                Verbose = true;
                FakeForklift server = new FakeForklift(port);
                if (args.Length > 2) server.Scenario(args[2]);
                server.Start();
                Console.WriteLine("가짜 지게차 대기 중: tcp:" + port + " (Ctrl+C로 끝)");
                while (true) Thread.Sleep(1000);
            }
            Verbose = args.Length > 0 && args[0] == "-v";
            try { RunAll(); }
            catch (System.Net.Sockets.SocketException e)
            {
                ++failures;
                Console.WriteLine("가상 장치 연결 오류: " + e.SocketErrorCode);
            }
            Console.WriteLine();
            Console.WriteLine("통과 " + passes + " · 실패 " + failures);
            return failures == 0 ? 0 : 1;
        }

        static void Check(bool condition, string what)
        {
            if (condition) ++passes; else ++failures;
            Console.WriteLine((condition ? "  통과  " : "  실패  ") + what);
        }

        /// <summary>화면 타이머가 하는 일(받은 줄 처리 + Tick)을 30ms마다 하며 조건을 기다린다.</summary>
        static bool Pump(Func<bool> condition, int timeoutMs)
        {
            long until = Clock.Ms + timeoutMs;
            while (Clock.Ms < until)
            {
                if (ticking) Step();
                if (condition()) return true;
                Thread.Sleep(30);
            }
            if (ticking) Step();
            return condition();
        }

        static void Step()
        {
            Link link = ctl.Link;
            if (link != null)
            {
                string line;
                while (link.Lines.TryDequeue(out line))
                {
                    if (Verbose) Console.WriteLine("    < " + line);
                    ctl.OnLine(line);
                }
                if (link.Failure != null && ctl.Connected) ctl.Detach(link.Failure);
            }
            ctl.Tick();
        }

        static void Wait(int ms) { Pump(delegate { return false; }, ms); }

        static void Connect(int port)
        {
            ctl.BeginConnecting();
            ctl.Attach(new TcpLink("127.0.0.1", port), "tcp:" + port);
        }

        const int TestPort = 5601;
        const int PermitWaitMs = 4 * Link.HeartbeatMs;

        static void RunAll()
        {
            fake = new FakeForklift(TestPort);
            fake.StageMs = 700;
            fake.Start();
            try
            {
                ctl = new Controller();
                if (Verbose) ctl.Logged += delegate (string text) { Console.WriteLine("    [기록] " + text); };
                CheckConnection();
                PrepareFork();
                StartJob();
                StopAndResume();
                DetectUiFreeze();
                CompleteJob();
                ConfirmCargo();
                BlockRecovery();
                DetectSilence();
                RetryStop();
                DetectDisconnect();
                ParseReplies();
            }
            finally
            {
                fake.Stop();
            }
        }

        static void CheckConnection()
        {
            Console.WriteLine("1. 연결과 첫 상태");
            Connect(TestPort);
            Check(Pump(delegate { return ctl.State.LinkOk; }, 2500), "LINK OK 수신, 연결됨으로 표시");
            Check(Pump(delegate { return ctl.State.NeedsInit; }, 2000), "NEED INIT 수신 → 출발 위치 준비 화면");
            Check(ctl.OperatorStatus == "출발 위치 준비", "상태 글: " + ctl.OperatorStatus);
            Check(ctl.State.LoadOccupancy == "111111" && ctl.State.UnloadOccupancy == "000000", "칸 상태 OCC 수신");
            Check(Pump(delegate { return fake.Read(f => f.PermitBytes) >= 2; }, PermitWaitMs),
                "초기 상태 수신 후에도 주행 허가 V 반복 수신");
            ctl.FrontIrEnabled = true;
            Check(Pump(delegate { return fake.Read(f => f.IrBytes) > 0; }, PermitWaitMs), "전방 IR 조회 송신");
            ctl.FrontIrEnabled = false;
        }

        static void PrepareFork()
        {
            Console.WriteLine("2. 포크 내림(누르고 있기)과 준비 완료");
            ctl.BeginLower();
            Wait(450);
            ctl.EndLower();
            int lowered = fake.Read(delegate (FakeForklift f) { return f.LowerBytes; });
            Check(lowered >= 4 && lowered <= 6, "누르는 동안 L이 약 0.1초마다 감 (" + lowered + "개)");
            Wait(300);
            Check(fake.Read(delegate (FakeForklift f) { return f.LowerBytes; }) == lowered, "떼면 L이 멈춤");
            ctl.Ready();
            Check(Pump(delegate { return ctl.State.IsReady; }, 2000), "준비 완료 → READY");
            Check(ctl.OperatorStatus == "작업 준비 완료", "상태 글: " + ctl.OperatorStatus);
        }

        static void StartJob()
        {
            Console.WriteLine("3. 칸 선택과 작업 시작");
            Check(!ctl.CanStart, "칸을 고르기 전에는 작업 시작 불가");
            ctl.SelectCell('2');
            ctl.SelectCell('B');
            Check(Pump(delegate { return ctl.State.SelectedLoad == '2' && ctl.State.SelectedUnload == 'B'; }, 2000), "SELECT 2B 수신");
            Check(ctl.CanStart, "작업 시작 가능");
            fake.StageMs = 5000;   // 4·5번 시험 동안 같은 주행 단계에 머물게
            ctl.Start();
            Check(Pump(delegate { return ctl.State.JobActive && ctl.State.MotionState == "TO LOAD"; }, 2000), "작업 시작 → ST TO LOAD, JOB 2>B");
            Check(ctl.OperatorStatus == "상차장으로 이동 중", "상태 글: " + ctl.OperatorStatus);
        }

        static void StopAndResume()
        {
            Console.WriteLine("4. 비상 정지와 계속 진행");
            Check(ctl.CanStop, "비상 정지 가능");
            ctl.RequestStop();
            Check(ctl.Link.Permit == false, "정지 요청 즉시 허가 끊음(K)");
            Check(Pump(delegate { return ctl.StopConfirmed && ctl.State.Emergency; }, 1500), "STOPPED 응답 → 정지 확인, 비상 상태");
            Check(fake.Read(delegate (FakeForklift f) { return f.State; }) == "EMERGENCY", "가짜 지게차가 실제로 정지");
            Check(Pump(delegate { return ctl.State.StopCause == 1; }, 1500), "정지 원인 01(비상 정지 버튼)");
            Check(ctl.BannerText.StartsWith("비상 정지 버튼을 눌렀습니다."), "경고 띠: " + ctl.BannerText.Replace("\n", " / "));
            int stopFrames = fake.Read(delegate (FakeForklift f) { return f.StopFrames; });
            Check(stopFrames >= 1 && stopFrames <= 2, "정지 프레임 " + stopFrames + "번 (응답 오면 재전송 멈춤)");
            Check(Pump(delegate { return ctl.Link.Permit; }, 500), "정지 확인 뒤 다시 허가 V");
            Check(ctl.ContinueVisible && ctl.ReturnVisible, "계속/복귀 버튼 보임");
            ctl.BeginHold('G');
            Wait(500);
            ctl.EndHold();
            Wait(300);
            Check(fake.Read(delegate (FakeForklift f) { return f.ResumeFrames; }) == 0, "0.5초만 누르면 계속 명령 안 감");
            ctl.BeginHold('G');
            Check(Pump(delegate { return !ctl.State.Emergency; }, 2500), "1초 누르면 계속 진행 → EM CLEAR");
            Check(Pump(delegate { return ctl.State.MotionState == "TO LOAD" || ctl.State.MotionState == "APPROACH"; }, 1500),
                "멈춘 단계부터 이어서 주행 (" + ctl.State.MotionState + ")");
        }

        static void DetectUiFreeze()
        {
            Console.WriteLine("5. 화면 멈춤 감시: 1초 넘게 화면이 멈추면 K로 지게차를 세움");
            ticking = false;
            Wait(1700);
            ticking = true;
            Check(fake.Read(delegate (FakeForklift f) { return f.State == "EMERGENCY" && f.Reason == 'B'; }), "화면 멈춤 → 가짜 지게차 비상 B");
            Check(Pump(delegate { return ctl.State.Emergency && ctl.State.EmergencyReason == 'B'; }, 2000), "화면 복귀 뒤 비상 B 표시");
            Check(Pump(delegate { return ctl.State.StopCause == 2; }, 1500), "정지 원인 02: " + ctl.EmergencyMessage());
            ctl.BeginHold('G');
            Check(Pump(delegate { return !ctl.State.Emergency; }, 2500), "계속 진행으로 다시 출발");
        }

        static void CompleteJob()
        {
            Console.WriteLine("6. 작업 끝까지");
            fake.StageMs = 700;
            Check(Pump(delegate { return !ctl.State.JobActive && ctl.State.MotionState == "WAIT"; }, 9000), "하차 후 복귀 → JOB NONE, ST WAIT");
            Check(Pump(delegate { return ctl.State.LoadOccupancy == "111111"; }, 3500), "작업 종료 후 칸 상태 처음으로");
        }

        static void ConfirmCargo()
        {
            Console.WriteLine("7. 화물 위치 확인(CHECK)");
            fake.ForceCheck(2, 4);
            Check(Pump(delegate { return ctl.NeedsCheck; }, 4000), "CHECK 1234 3E 수신 → 확인 패널");
            Check(ctl.State.Recovery == "CHECK 1234 3E", "기록: " + ctl.State.Recovery);
            Check(ctl.OperatorStatus == "작업 기록 확인 필요", "상태 글: " + ctl.OperatorStatus);
            ctl.ConfirmOccupancy(ctl.State.Recovery, '0', '1');
            Check(Pump(delegate { return !ctl.NeedsCheck && ctl.State.Recovery.Length == 0; }, 2500), "@M123401 → CHECK CLEAR");
            Check(Pump(delegate { return ctl.State.UnloadOccupancy == "000010"; }, 2500), "하차 E 칸이 화물 있음으로 바뀜");
        }

        static void BlockRecovery()
        {
            Console.WriteLine("8. 복귀 불가 원인(T)은 계속/복귀 버튼을 숨김");
            fake.ForceEmergency('T', 0x32);
            Check(Pump(delegate { return ctl.State.Emergency && ctl.State.StopCause == 0x32; }, 2500), "비상 T, 원인 32");
            Check(!ctl.ContinueVisible && !ctl.ReturnVisible, "계속/복귀 숨김");
            Check(ctl.BannerText.Contains("지게차를 시작 위치에 놓고"), "경고 띠에 수동 복구 안내");
        }

        static void DetectSilence()
        {
            Console.WriteLine("9. 지게차 응답 없음 → 허가 끊음, 다시 응답하면 회복");
            fake.Silent = true;
            Check(Pump(delegate { return ctl.CenterSilent; }, 3500), "2.5초 응답 없음 판정");
            Check(!ctl.Link.Permit, "응답 없으면 V 대신 K");
            Check(ctl.BannerText.Contains("지게차 응답이 없습니다."), "경고 띠: 응답 없음");
            int kills = fake.Read(delegate (FakeForklift f) { return f.KillBytes; });
            Wait(500);
            Check(fake.Read(delegate (FakeForklift f) { return f.KillBytes; }) > kills, "가짜 지게차가 K를 받음");
            fake.Silent = false;
            Check(Pump(delegate { return ctl.State.LinkOk && !ctl.CenterSilent; }, 2500), "응답 회복 → 연결됨");
        }

        static void RetryStop()
        {
            Console.WriteLine("10. 정지 응답이 안 오면 4번 보내고 '정지 확인 필요'");
            fake.ForceWait();
            ctl.Detach("");
            fake.DropClient();
            Wait(200);
            Connect(TestPort);
            Check(Pump(delegate { return ctl.State.LinkOk && !ctl.State.Emergency && ctl.CanStop; }, 3500), "다시 연결, 비상 아님");
            fake.Silent = true;
            Wait(100);
            int before = fake.Read(delegate (FakeForklift f) { return f.StopFrames; });
            ctl.RequestStop();
            Check(Pump(delegate { return ctl.RetryStop; }, 2000), "응답 없음 → 정지 재시도 표시");
            int frames = fake.Read(delegate (FakeForklift f) { return f.StopFrames; }) - before;
            Check(frames == 4, "정지 프레임 4번 보냄 (" + frames + "번)");
            Check(fake.Read(delegate (FakeForklift f) { return f.State; }) == "EMERGENCY", "응답은 없어도 지게차는 정지");
            Check(ctl.StopButtonText == "정지 재시도", "버튼 글: " + ctl.StopButtonText);
            Check(!ctl.Link.Permit, "정지 확인 전에는 허가 끊음 유지");
            fake.Silent = false;
            ctl.RequestStop();
            Check(Pump(delegate { return ctl.StopConfirmed; }, 2000), "재시도로 STOPPED 확인");
        }

        static void DetectDisconnect()
        {
            Console.WriteLine("11. 블루투스 끊김");
            fake.DropClient();
            Check(Pump(delegate { return !ctl.Connected; }, 2000), "끊김 감지 → 연결 안 됨");
            Check(ctl.OperatorStatus == "지게차를 연결하세요", "상태 글: " + ctl.OperatorStatus);
        }

        static void ParseReplies()
        {
            Console.WriteLine("12. 줄 해석");
            Check(CenterMessage.Parse("EMERGENCY B 0A").Type == MsgType.Emergency, "EMERGENCY B 0A");
            Check(CenterMessage.Parse("SELECT 3-").LoadCell == '3', "SELECT 3-");
            Check(CenterMessage.Parse("JOB 1>A").Type == MsgType.Job, "JOB 1>A");
            Check(CenterMessage.Parse("STOP WHY 0A 36").Type == MsgType.StopCause, "STOP WHY 0A 36");
            Check(LineReading.Parse("POS 0812/0903/0120 2B") != null && LineReading.Parse("POS 0812/0903/0120 2B").Position, "POS 줄");
            Check(Controller.IssueText("NAK 3F") != null, "NAK xx → 복구 거절 알림");
            Check(Controller.IssueText("NAK START POSITION").StartsWith("포크를 내리고"), "출발 위치 거절 알림");
        }
    }
}
