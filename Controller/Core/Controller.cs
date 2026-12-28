// 휴대폰 앱 MainActivity의 판단(정지 재시도, 상태 요청, 응답 없음 판정, 복구 명령)을 화면과 떼어 옮겼다.
// 화면 스레드에서만 부른다. 실제 송신은 Link의 쓰기 스레드가 한다.
using System;
using System.Globalization;

namespace ForkliftPc
{
    enum BannerKind { None, Emergency, Warning }

    sealed partial class Controller
    {
        public const int StopAttempts = 4;
        public const long CenterReplyTimeoutMs = 2500, SnapshotIntervalMs = 3000, InitialSnapshotRetryMs = 1200;
        public const long FrontIrIntervalMs = 400, HoldMs = 1000, LowerIntervalMs = 100, StopRetryMs = 250;

        public readonly ControllerState State = new ControllerState();
        Link link;
        public bool Connected { get; private set; }
        public bool Connecting { get; private set; }
        public string DeviceName { get; private set; }

        bool lowering, stopFailed, stopConfirmed, boardStopPending;
        string stopId = "", stopDevice = "";
        int stopAttempts;
        long nextStopAt = long.MaxValue;
        long lastSync, lastCenterReply;
        bool retriedInitialSync, seenLinkOk, centerSilent;
        string lastLinkLine = "";
        long recoverySyncAt = -1;
        char holdAction;
        long holdUntil = -1;
        long nextLowerAt;
        int nextId = Environment.TickCount;

        public bool FrontIrEnabled;
        long nextIrAt;
        public char FrontIr;          // '0' 감지, '1' 없음, '-' 센서 응답 없음, '\0' 아직 없음
        public long FrontIrAt = -1;
        public string LineValues = "";
        public long LineAt = -1;
        public string PositionValues = "";
        public string Zone = "";

        /// <summary>기록에 남길 일(송신 명령, 정지 원인 등). 수신 줄 자체는 화면 쪽이 기록한다.</summary>
        public event Action<string> Logged;
        /// <summary>앱의 토스트에 해당하는 한국어 알림.</summary>
        public event Action<string> Noticed;

        public Controller() { DeviceName = ""; }

        public Link Link { get { return link; } }
        public bool Lowering { get { return lowering; } }
        public bool StopConfirmed { get { return stopConfirmed; } }
        public bool CenterSilent { get { return centerSilent; } }
        public bool HoldActive { get { return holdUntil >= 0; } }
        public char HoldingAction { get { return holdUntil >= 0 ? holdAction : '\0'; } }
        public long HoldRemaining { get { return holdUntil >= 0 ? Math.Max(0, holdUntil - Clock.Ms) : 0; } }

        void Log(string text) { if (Logged != null) Logged(text); }
        void Notice(string text) { if (Noticed != null) Noticed(text); }

        // ---------------- 연결 ----------------
        public void BeginConnecting()
        {
            State.Reset();
            Connecting = true;
        }

        public void ConnectFailed() { Connecting = false; }

        public void Attach(Link newLink, string deviceName)
        {
            bool retryStop = stopId.Length > 0 && stopDevice == deviceName;
            link = newLink;
            Connected = true;
            Connecting = false;
            DeviceName = deviceName;
            if (!retryStop) stopId = stopDevice = "";
            stopFailed = stopConfirmed = boardStopPending = false;
            lastCenterReply = lastSync = Clock.Ms;
            retriedInitialSync = seenLinkOk = centerSilent = false;
            lastLinkLine = "";
            recoverySyncAt = holdUntil = -1;
            lowering = false;
            FrontIr = '\0';
            FrontIrAt = LineAt = -1;
            LineValues = PositionValues = Zone = "";
            UpdatePermit();
            link.MarkUiAlive(Clock.Ms);
            link.Start();
            RequestSnapshot();
            if (retryStop) SendPendingStop();
        }

        public void Detach(string reason)
        {
            Connected = Connecting = false;
            recoverySyncAt = holdUntil = -1;
            StopLowering();
            stopFailed = stopFailed || boardStopPending || stopId.Length > 0;
            nextStopAt = long.MaxValue;
            stopConfirmed = boardStopPending = false;
            State.Reset();
            if (link != null)
            {
                link.Permit = false;
                link.Close();
                link = null;
            }
            if (reason.Length > 0) Log("연결 끊김: " + reason);
        }

        // ---------------- 수신 ----------------
        public void OnLine(string line)
        {
            long now = Clock.Ms;
            lastCenterReply = now;
            centerSilent = false;
            if (line == "IR 0" || line == "IR 1" || line == "IR -")
            {
                FrontIr = line[3];
                FrontIrAt = now;
                UpdatePermit();
                return;
            }
            bool linkReport = line == "LINK OK" || line == "LINK LOST";
            LineReading reading = LineReading.Parse(line);
            bool invalidReading = reading == null && (line.StartsWith("POS ") || (line.StartsWith("LINE ") && line != "LINE LOST"));
            string visible = invalidReading ? null : line;
            if (reading != null)
            {
                string values = string.Format(CultureInfo.InvariantCulture, "{0} / {1} / {2}",
                    Adc(reading.Left), Adc(reading.Center), Adc(reading.Right));
                if (reading.Position) PositionValues = values;
                else
                {
                    LineValues = values;
                    LineAt = now;
                }
            }
            if (line.Length == 6 && line.StartsWith("ZONE ")) Zone = line.Substring(5);
            CenterMessage message = CenterMessage.Parse(visible);
            if (message.Type == MsgType.StopCause)
            {
                int oldCause = State.StopCause;
                State.Apply(message);
                if (State.StopCause != oldCause) Log("비상 정지 " + State.EmergencyId + " · " + EmergencyMessage());
                UpdatePermit();
                return;
            }
            if (linkReport) lastLinkLine = line;
            bool previouslyOk = State.LinkOk;
            string previousEmergency = State.EmergencyId;
            if (reading != null && !reading.Position) State.Apply(message);
            else if (visible != null && !IsRunCalibrationSample(visible)) State.Apply(message);
            if (!State.LinkOk) recoverySyncAt = -1;
            else if (!previouslyOk)
            {
                if (seenLinkOk) recoverySyncAt = now + 600;
                seenLinkOk = true;
            }
            if (line == "EM CLEAR")
            {
                stopConfirmed = boardStopPending = false;
            }
            else if (line == "STOP PENDING")
            {
                boardStopPending = true;
                stopConfirmed = false;
                StopLowering();
                holdUntil = -1;
            }
            ShowActionIssue(line);
            if (previousEmergency != State.EmergencyId || !State.LinkOk) holdUntil = -1;
            if (!State.NeedsInit || !State.LinkOk) StopLowering();
            if (stopId.Length > 0 && line == "STOPPED " + stopId)
            {
                stopId = stopDevice = "";
                stopFailed = boardStopPending = false;
                nextStopAt = long.MaxValue;
                stopConfirmed = true;
                RequestSnapshot();
            }
            UpdatePermit();
        }

        static string Adc(int value) { return value > 1023 ? "----" : value.ToString("0000", CultureInfo.InvariantCulture); }

        static bool IsRunCalibrationSample(string line)
        {
            return line.Length >= 6 && line.StartsWith("CAL ") && "LCR".IndexOf(line[4]) >= 0 && line[5] == ' ';
        }

        void ShowActionIssue(string message)
        {
            string text = IssueText(message);
            if (text != null) Notice(text);
        }

        /// <summary>앱이 토스트로 띄우는 거절 알림 + 펌웨어의 나머지 알림.</summary>
        public static string IssueText(string message)
        {
            switch (message)
            {
                case "NAK START POSITION":
                case "NAK START SAMPLES": return "포크를 내리고 세 센서를 검정 출발선에 맞춰 주세요.";
                case "NAK EMPTY": return "상차 칸에 화물이 없습니다.";
                case "NAK FULL":
                case "NAK OCCUPANCY": return "현재 상·하차 칸의 화물 상태를 확인해 주세요.";
                case "NAK JOB LOCKED": return "작업 기록을 확인할 때까지 새 작업을 시작할 수 없습니다.";
                case "NAK STOP PENDING":
                case "NAK NO PERMIT": return "지게차가 주행 허가를 받지 못했습니다. 연결과 정지 상태를 확인해 주세요.";
                case "NAK CALIBRATION":
                case "NAK STORAGE ERROR": return "장비 점검이 필요합니다. 통신 기록을 확인하세요.";
                case "NAK SELECT CELLS": return "상차 칸과 하차 칸을 먼저 선택하세요.";
                case "NAK NEED INIT": return "포크를 내리고 [준비 완료]를 먼저 누르세요.";
                case "NAK LINK LOST": return "지게차가 이 컴퓨터의 연결 신호를 받지 못했습니다.";
                case "NAK FORKLIFT NOT IDLE": return "지게차가 대기 상태가 아니어서 받지 않았습니다.";
                case "NAK SAVING RECORD": return "작업 기록을 저장하는 중입니다. 잠시 후 다시 누르세요.";
                case "NAK STATE": return "지금 상태에서는 받을 수 없는 명령입니다.";
                case "CORNER SEARCH": return "모서리 회전 뒤 선을 찾는 중입니다.";
                case "SHELF SEARCH": return "선반 진입 회전 뒤 선을 찾는 중입니다.";
                case "TURN NO WINDOW": return "회전 중 새 주행선을 찾지 못했습니다.";
                case "CARGO ON FORK": return "포크에 화물이 있을 수 있습니다. 포크를 비우고 화물 위치를 확인하세요.";
                case "CARGO CHECK": return "화물 위치 확인이 필요합니다.";
                case "JOB READY TO RETRY": return "이전 작업을 다시 시작할 수 있습니다.";
                case "JOB ALREADY UNLOADED": return "이전 작업은 이미 하차를 마쳤습니다.";
            }
            if (message.Length == 6 && message.StartsWith("NAK ")) return "지게차가 복구 명령을 받아들이지 않았습니다. 정지 원인을 확인해 주세요.";
            return null;
        }

    }
}
