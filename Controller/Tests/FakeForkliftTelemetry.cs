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
        void ReportAll()
        {
            pending[(int)Report.Link] = pending[(int)Report.LinkDetail] = pending[(int)Report.Emergency] = true;
            if (State == "EMERGENCY") pending[(int)Report.StopCause] = true;
            if (StopRequested) pending[(int)Report.StopPending] = true;
            pending[(int)Report.Recovery] = pending[(int)Report.Occupancy] = pending[(int)Report.Job] = true;
            pending[(int)Report.Selection] = pending[(int)Report.Ready] = pending[(int)Report.Zone] = true;
            pending[(int)Report.Status] = true;
        }

        void Service()
        {
            long now = Now;
            bool fresh = PhoneFresh;
            if (fresh != linkWasFresh)
            {
                linkWasFresh = fresh;
                ReportAll();
            }
            bool ready = StartBlock() == null;
            if (ready != readyWas)
            {
                readyWas = ready;
                pending[(int)Report.Ready] = true;
            }
            if (now - lastLinkReport >= 1000)
            {
                lastLinkReport = now;
                pending[(int)Report.Link] = pending[(int)Report.Ready] = true;
                if (StopRequested) pending[(int)Report.StopPending] = true;
            }
            if (fresh && now - lastLineReport >= 1000)
            {
                lastLineReport = now;
                pending[(int)Report.Line] = true;
            }
            if (IsMoving && !Permitted) RevokePermit("0.6초 동안 V 없음");
            if (!IsMoving || now - stageStart < StageMs) return;
            int index = Array.IndexOf(Moving, State);
            if (State == "LIFT UP") LoadMask &= ~(1 << JobLoad);
            if (State == "UNLOAD") UnloadMask |= 1 << JobUnload;
            if (State == "TO LOAD") Zone = 1;
            if (State == "REVERSE" && Zone == 1) Zone = 3;
            if (State == "RETURN")
            {
                JobActive = false;
                SelLoad = SelUnload = -1;
                LoadMask = 0x3F;
                UnloadMask = 0;
                pending[(int)Report.Job] = pending[(int)Report.Occupancy] = pending[(int)Report.Selection] = true;
                Enter("WAIT");
                Log("작업 끝 → WAIT");
                return;
            }
            string next = Moving[index + 1];
            if (State == "REVERSE" && UnloadDone) next = "RETURN";
            Enter(next);
        }

        bool UnloadDone { get { return (UnloadMask & (1 << JobUnload)) != 0; } }

        // ---------------- 송신 ----------------
        string MakeReport(Report kind)
        {
            switch (kind)
            {
                case Report.Ack:
                    ackIsStop = false;
                    return ack;
                case Report.Emergency:
                    return State != "EMERGENCY" ? "EM CLEAR"
                        : "EMERGENCY " + Reason + " " + EmergencyId.ToString("X2", CultureInfo.InvariantCulture);
                case Report.StopPending: return StopRequested ? "STOP PENDING" : "";
                case Report.StopCause:
                    return State == "EMERGENCY" ? "STOP WHY " + EmergencyId.ToString("X2", CultureInfo.InvariantCulture) + " " +
                        Cause.ToString("X2", CultureInfo.InvariantCulture) : "";
                case Report.Link: return PhoneFresh ? "LINK OK" : "LINK LOST";
                case Report.LinkDetail: return PhoneFresh ? "" : "LINK PHONE LOST";
                case Report.Notice: return notice;
                case Report.Recovery:
                    return RequiresCheck ? "CHECK " + JobId.ToString("X4", CultureInfo.InvariantCulture) + " " +
                        (char)('1' + JobLoad) + (char)('A' + JobUnload) : "CHECK CLEAR";
                case Report.Occupancy:
                    {
                        StringBuilder text = new StringBuilder("OCC ");
                        for (int i = 0; i < 6; i++) text.Append(RequiresCheck && i == JobLoad ? '?' : (LoadMask & (1 << i)) != 0 ? '1' : '0');
                        text.Append(' ');
                        for (int i = 0; i < 6; i++) text.Append(RequiresCheck && i == JobUnload ? '?' : (UnloadMask & (1 << i)) != 0 ? '1' : '0');
                        return text.ToString();
                    }
                case Report.Job:
                    return JobActive || RequiresCheck ? "JOB " + (char)('1' + JobLoad) + ">" + (char)('A' + JobUnload) : "JOB NONE";
                case Report.Selection:
                    return "SELECT " + (SelLoad < 0 ? '-' : (char)('1' + SelLoad)) + (SelUnload < 0 ? '-' : (char)('A' + SelUnload));
                case Report.Ready:
                    return State == "INIT" ? "NEED INIT" : StartBlock() == null ? "READY" : "NOT READY";
                case Report.Zone:
                    return JobActive && State != "EMERGENCY" ? "ZONE " + Zone : "";
                case Report.Status:
                    switch (State)
                    {
                        case "WAIT": return "ST WAIT";
                        case "EMERGENCY":
                        case "INIT": return "";
                        default: return "ST " + State;
                    }
                case Report.Line: return "LINE 0812/0903/0120";
                case Report.FrontIr: return "IR 1";
            }
            return "";
        }

        void Transmit(Socket socket)
        {
            if (socket == null || Silent) return;
            long now = Now;
            if (!replyScheduled || now - replyStart >= ReplyWindowMs || now - lastPhoneByte < RxQuietMs || now < nextTxAt) return;
            for (int kind = 0; kind < (int)Report.Count; kind++)
            {
                if (!pending[kind]) continue;
                pending[kind] = false;
                string line = MakeReport((Report)kind);
                if (line.Length == 0) continue;
                byte[] data = Encoding.ASCII.GetBytes(line + "\n");
                socket.Send(data);
                nextTxAt = now + data.Length;   // 9600bps ≈ 1바이트/ms
                if (Program.Verbose) Console.WriteLine("[가짜] > " + line);
                return;
            }
        }
    }
}
