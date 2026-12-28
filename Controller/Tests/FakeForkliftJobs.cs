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
        void RevokePermit(string why)
        {
            HeardPermit = false;
            if (State != "INIT" && State != "WAIT" && State != "EMERGENCY")
            {
                Log("허가 끊김(" + why + ") → 비상 B");
                Engage('B', 0x02);
            }
        }

        string StartBlock()
        {
            if (State == "INIT") return "NAK NEED INIT";
            if (!PhoneFresh) return "NAK LINK LOST";
            if (StopRequested || State == "EMERGENCY") return "NAK STOP PENDING";
            if (!Permitted) return "NAK NO PERMIT";
            if (State != "WAIT") return "NAK FORKLIFT NOT IDLE";
            if (RequiresCheck) return "NAK JOB LOCKED";
            return null;
        }

        void RequestStart()
        {
            string block = StartBlock();
            if (block != null) { SetNotice(block); return; }
            if (SelLoad < 0 || SelUnload < 0) { SetNotice("NAK SELECT CELLS"); return; }
            if ((LoadMask & (1 << SelLoad)) == 0 || (UnloadMask & (1 << SelUnload)) != 0) { SetNotice("NAK OCCUPANCY"); return; }
            JobActive = true;
            JobLoad = SelLoad;
            JobUnload = SelUnload;
            Zone = 0;
            pending[(int)Report.Job] = true;
            Enter("TO LOAD");
            Log("작업 시작 " + (char)('1' + JobLoad) + ">" + (char)('A' + JobUnload));
        }

        void Enter(string next)
        {
            State = next;
            stageStart = Now;
            pending[(int)Report.Status] = pending[(int)Report.Ready] = pending[(int)Report.Emergency] = true;
            pending[(int)Report.Zone] = true;
        }

        void Engage(char reason, int cause)
        {
            if (State == "EMERGENCY") return;
            Previous = State;
            Reason = reason;
            Cause = cause;
            ManualRecovery = State == "INIT" || State == "LIFT UP" || State == "UNLOAD" || "TNL".IndexOf(reason) >= 0;
            if (ManualRecovery && "TNL".IndexOf(reason) < 0) Reason = 'T';
            EmergencyId = (EmergencyId + 1) & 0xFF;
            Enter("EMERGENCY");
            pending[(int)Report.StopCause] = true;
        }

        bool AllowRecovery(char kind)
        {
            if (State != "EMERGENCY" || StopRequested || !Permitted || ManualRecovery) return false;
            if (Reason == 'A' && kind == 'G') return false;
            return kind == 'G' || JobActive;
        }

        void Recover(char kind)
        {
            if (kind == 'G') Enter(Previous);
            else Enter("RETURN");
        }

        /// <summary>시험: 작업 기록 확인(CHECK) 상태를 만든다.</summary>
        public void ForceCheck(int load, int unload)
        {
            lock (gate)
            {
                RequiresCheck = true;
                JobLoad = load;
                JobUnload = unload;
                JobActive = false;
                if (State != "EMERGENCY") Enter("WAIT");
                pending[(int)Report.Recovery] = pending[(int)Report.Occupancy] = pending[(int)Report.Job] = true;
            }
        }

        /// <summary>화면 점검용 시작 상태: init, ready, running, emergency, check.</summary>
        public void Scenario(string name)
        {
            lock (gate)
            {
                switch (name)
                {
                    case "ready":
                        Enter("WAIT");
                        SelLoad = 1;
                        SelUnload = 1;
                        break;
                    case "running":
                    case "emergency":
                        StageMs = 600000;
                        JobActive = true;
                        JobLoad = 1;
                        JobUnload = 1;
                        Zone = 1;
                        Enter("TO LOAD");
                        HeardPermit = true;
                        lastPermit = Now + 3000;   // 화면이 붙을 시간을 준다
                        if (name == "emergency") Engage('R', 0x03);
                        break;
                    case "check":
                        RequiresCheck = true;
                        JobLoad = 2;
                        JobUnload = 4;
                        Enter("WAIT");
                        break;
                }
            }
        }

        /// <summary>시험: 비상을 풀고 대기 상태로 둔다.</summary>
        public void ForceWait()
        {
            lock (gate)
            {
                RequiresCheck = false;
                JobActive = false;
                pending[(int)Report.Recovery] = pending[(int)Report.Job] = true;
                Enter("WAIT");
            }
        }

        /// <summary>시험: 특정 원인으로 비상 정지를 건다.</summary>
        public void ForceEmergency(char reason, int cause)
        {
            lock (gate) Engage(reason, cause);
        }

        public T Read<T>(Func<FakeForklift, T> read)
        {
            lock (gate) return read(this);
        }

        void SetNotice(string text)
        {
            notice = text;
            pending[(int)Report.Notice] = true;
            Log("알림 " + text);
        }

    }
}
