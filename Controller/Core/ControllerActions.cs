using System;
using System.Globalization;

namespace ForkliftPc
{
    sealed partial class Controller
    {
        // ---------------- 주기 처리 (화면 타이머) ----------------
        public void Tick()
        {
            long now = Clock.Ms;
            if (link != null) link.MarkUiAlive(now);
            if (!Connected) return;
            if (!centerSilent && now - lastCenterReply >= CenterReplyTimeoutMs)
            {
                centerSilent = true;
                State.MarkCenterSilent();
                StopLowering();
                recoverySyncAt = holdUntil = -1;
                Log("지게차 응답 없음 (2.5초)");
            }
            if (lastLinkLine.Length == 0 && !retriedInitialSync && now - lastSync >= InitialSnapshotRetryMs)
            {
                retriedInitialSync = true;
                RequestSnapshot();
            }
            else if (now - lastSync >= SnapshotIntervalMs)
            {
                RequestSnapshot();
            }
            if (recoverySyncAt >= 0 && now >= recoverySyncAt)
            {
                recoverySyncAt = -1;
                RequestSnapshot();
            }
            if (stopId.Length > 0 && !stopFailed && now >= nextStopAt) TickStop(now);
            if (lowering)
            {
                if (!ControlsAvailable || !State.NeedsInit) StopLowering();
                else if (now >= nextLowerAt)
                {
                    link.Send("L");
                    nextLowerAt = now + LowerIntervalMs;
                }
            }
            if (holdUntil >= 0 && now >= holdUntil)
            {
                holdUntil = -1;
                SendRecovery(holdAction);
            }
            if (FrontIrEnabled && now >= nextIrAt && !WaitingForStop)
            {
                link.RequestIr();
                nextIrAt = now + FrontIrIntervalMs;
            }
            UpdatePermit();
        }

        void UpdatePermit()
        {
            if (link != null) link.Permit = Connected && !centerSilent && !WaitingForStop;
        }

        void RequestSnapshot()
        {
            if (!Connected || link == null) return;
            link.RequestSnapshot();
            lastSync = Clock.Ms;
        }

        void SendCommand(string text, string logText)
        {
            if (!Connected || link == null) return;
            link.Send(text);
            Log("> " + logText);
        }

        // ---------------- 비상 정지 ----------------
        string CommandId()
        {
            nextId = (nextId + 1) & 0xFF;
            return nextId.ToString("X2", CultureInfo.InvariantCulture);
        }

        public bool RetryStop { get { return stopFailed || (boardStopPending && stopId.Length == 0); } }

        public bool CanStop
        {
            get { return Connected && (RetryStop || (!State.Emergency && !stopConfirmed && stopId.Length == 0)); }
        }

        public void RequestStop()
        {
            if (!Connected) return;
            if (stopId.Length == 0)
            {
                stopId = CommandId();
                stopDevice = DeviceName;
            }
            SendPendingStop();
        }

        void SendPendingStop()
        {
            StopLowering();
            holdUntil = -1;
            stopAttempts = 0;
            stopFailed = false;
            stopConfirmed = false;
            UpdatePermit();
            TickStop(Clock.Ms);
        }

        void TickStop(long now)
        {
            if (!Connected || stopId.Length == 0) return;
            if (stopAttempts >= StopAttempts)
            {
                stopFailed = true;
                nextStopAt = long.MaxValue;
                Log("정지 응답(STOPPED " + stopId + ")을 받지 못했습니다.");
            }
            else
            {
                SendCommand("@H" + stopId + "\n", "@H" + stopId + (stopAttempts > 0 ? " (재전송 " + stopAttempts + ")" : ""));
                ++stopAttempts;
                nextStopAt = now + StopRetryMs;
            }
        }

        public bool WaitingForStop { get { return stopId.Length > 0 || stopFailed || boardStopPending; } }
        public bool ControlsAvailable { get { return Connected && State.LinkOk && !WaitingForStop; } }

        // ---------------- 작업 ----------------
        public bool ReadyUi { get { return ControlsAvailable && State.IsReady && !stopConfirmed; } }

        public bool WorkSelected
        {
            get
            {
                char load = State.SelectedLoad, unload = State.SelectedUnload;
                return load != '\0' && unload != '\0'
                    && State.LoadOccupancy[load - '1'] == '1'
                    && State.UnloadOccupancy[unload - 'A'] == '0';
            }
        }

        public bool CanStart { get { return ReadyUi && WorkSelected; } }

        public void SelectCell(char cell)
        {
            if (!Cells.IsLoad(cell) && !Cells.IsUnload(cell)) return;
            SendCommand(cell.ToString(), cell.ToString());
        }

        public void Start()
        {
            if (!CanStart) return;
            SendCommand("S", "S (작업 시작)");
        }

        // ---------------- 준비 ----------------
        public bool PrepVisible { get { return Connected && State.NeedsInit; } }
        public bool CanPrepare { get { return ControlsAvailable && !State.MeasuringStartCalibration; } }

        public void BeginLower()
        {
            if (!CanPrepare || !State.NeedsInit || lowering) return;
            lowering = true;
            link.Send("L");
            nextLowerAt = Clock.Ms + LowerIntervalMs;
            Log("> L (포크 내림 누르는 중)");
        }

        public void EndLower()
        {
            if (!lowering) return;
            StopLowering();
            Log("> L 끝");
        }

        void StopLowering() { lowering = false; }

        public void Ready()
        {
            if (!CanPrepare || lowering) return;
            SendCommand("Y", "Y (준비 완료)");
        }

        // ---------------- 계속 / 복귀 ----------------
        public bool Recoverable
        {
            get
            {
                return ControlsAvailable && State.Emergency && State.EmergencyId.Length > 0
                    && "TNL".IndexOf(State.EmergencyReason) < 0;
            }
        }

        public bool ContinueVisible { get { return Recoverable && State.EmergencyReason != 'A'; } }
        public bool ReturnVisible { get { return Recoverable && State.JobActive; } }

        public void BeginHold(char action)
        {
            if (action == 'G' ? !ContinueVisible : !ReturnVisible) return;
            holdAction = action;
            holdUntil = Clock.Ms + HoldMs;
        }

        public void EndHold() { holdUntil = -1; }

        void SendRecovery(char action)
        {
            char reason = State.EmergencyReason;
            if (!ControlsAvailable || State.EmergencyId.Length == 0 || "TNL".IndexOf(reason) >= 0 ||
                (action == 'G' && reason == 'A')) return;
            string id = CommandId();
            SendCommand("@" + action + id + State.EmergencyId + "\n",
                "@" + action + id + State.EmergencyId + (action == 'G' ? " (계속 진행)" : " (복귀)"));
        }

        // ---------------- 화물 위치 확인 ----------------
        public bool NeedsCheck
        {
            get { return State.Recovery.StartsWith("CHECK ") && !State.NeedsInit && !State.Emergency; }
        }

        public bool CanCheck { get { return NeedsCheck && ControlsAvailable; } }

        public void ConfirmOccupancy(string recovery, char load, char unload)
        {
            if (ControlsAvailable && recovery == State.Recovery && recovery.StartsWith("CHECK ") &&
                !State.NeedsInit && !State.Emergency)
            {
                string frame = "@M" + recovery.Substring(6, 4) + load + unload;
                SendCommand(frame + "\n", frame + " (상차 " + recovery[11] + "=" + (load == '1' ? "화물 있음" : "비어 있음") +
                    ", 하차 " + recovery[12] + "=" + (unload == '1' ? "화물 있음" : "비어 있음") + ")");
            }
        }

    }
}
