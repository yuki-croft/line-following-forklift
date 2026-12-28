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
        // ---------------- 수신 ----------------
        void Accept(char c)
        {
            long now = Now;
            lastPhoneByte = now;
            if (frameReading && now - frameLastByte >= GapTimeoutMs) frameReading = false;
            frameLastByte = now;
            if (c == '@')
            {
                frameReading = true;
                frame.Length = 0;
                return;
            }
            if (frameReading)
            {
                if (c == '\n')
                {
                    frameReading = false;
                    if (frame.Length > 0) HandleFrame(frame.ToString());
                    return;
                }
                frame.Append(c);
                if (frame.Length == 1 && c == 'H')
                {
                    ++StopPrefixes;
                    StopRequested = true;
                    HeardPermit = false;
                    Engage('C', 0x01);
                    pending[(int)Report.StopPending] = true;
                }
                return;
            }
            HandleByte(c);
        }

        void OpenReplyWindow(bool force)
        {
            long now = Now;
            if (force || !replyScheduled || now - replyStart >= ReplyWindowMs)
            {
                replyStart = now;
                replyScheduled = true;
            }
        }

        void HandleByte(char c)
        {
            long now = Now;
            switch (c)
            {
                case 'V':
                case 'K':
                    phoneHeard = true;
                    lastPhone = now;
                    OpenReplyWindow(true);
                    if (c == 'V' && !StopRequested)
                    {
                        ++PermitBytes;
                        HeardPermit = true;
                        lastPermit = now;
                    }
                    else
                    {
                        ++KillBytes;
                        RevokePermit("K 수신");
                    }
                    break;
                case 'R':
                    ++SnapshotBytes;
                    OpenReplyWindow(false);
                    ReportAll();
                    break;
                case 'I':
                    ++IrBytes;
                    if (PhoneFresh) pending[(int)Report.FrontIr] = true;
                    break;
                case 'S':
                    RequestStart();
                    break;
                case 'L':
                case 'Y':
                    if (State != "INIT" || !Permitted || StopRequested) return;
                    if (c == 'L') { ++LowerBytes; return; }
                    Enter("WAIT");
                    Log("준비 완료 → WAIT");
                    break;
                default:
                    if ((c >= '1' && c <= '6') || (c >= 'A' && c <= 'F'))
                    {
                        string block = StartBlock();
                        if (block != null) { SetNotice(block); return; }
                        if (c <= '6') SelLoad = c - '1'; else SelUnload = c - 'A';
                        pending[(int)Report.Selection] = true;
                    }
                    break;
            }
        }

        void HandleFrame(string data)
        {
            int id, incident;
            if (data[0] == 'H' && data.Length == 3 && Hex(data.Substring(1, 2), out id))
            {
                ++StopFrames;
                Engage('C', 0x01);
                StopRequested = false;
                QueueAck('H', id, true);
                OpenReplyWindow(false);
                Log("정지 프레임 " + data);
                return;
            }
            if ((data[0] == 'G' || data[0] == 'X') && data.Length == 5 &&
                Hex(data.Substring(1, 2), out id) && Hex(data.Substring(3, 2), out incident))
            {
                ++ResumeFrames;
                if (!Permitted || StopRequested)
                {
                    QueueAck(data[0], id, false);
                    return;
                }
                if (id == resumeId && incident == resumeIncident && data[0] == resumeKind)
                {
                    QueueAck(data[0], id, resumeAccepted);
                    return;
                }
                resumeId = id;
                resumeIncident = incident;
                resumeKind = data[0];
                resumeAccepted = incident == EmergencyId && AllowRecovery(data[0]);
                if (resumeAccepted) Recover(data[0]);
                QueueAck(data[0], id, resumeAccepted);
                pending[(int)Report.Emergency] = true;
                Log((data[0] == 'G' ? "계속 " : "복귀 ") + (resumeAccepted ? "받음" : "거절"));
                return;
            }
            if (data[0] == 'M' && data.Length == 7 && Hex(data.Substring(1, 4), out id) && id == JobId &&
                RequiresCheck && State == "WAIT" && PhoneFresh && Permitted && !StopRequested &&
                (data[5] == '0' || data[5] == '1') && (data[6] == '0' || data[6] == '1'))
            {
                ++CheckFrames;
                LoadMask = (LoadMask & ~(1 << JobLoad)) | (data[5] == '1' ? 1 << JobLoad : 0);
                UnloadMask = (UnloadMask & ~(1 << JobUnload)) | (data[6] == '1' ? 1 << JobUnload : 0);
                RequiresCheck = false;
                pending[(int)Report.Recovery] = pending[(int)Report.Occupancy] = pending[(int)Report.Job] = true;
                pending[(int)Report.Ready] = true;
                Log("화물 위치 확인 " + data);
                return;
            }
            ++BadFrames;
            SetNotice("NAK STATE");
        }

        static bool Hex(string text, out int value)
        {
            return int.TryParse(text, NumberStyles.HexNumber, CultureInfo.InvariantCulture, out value);
        }

        void QueueAck(char kind, int id, bool accepted)
        {
            if (ackIsStop && kind != 'H') return;
            ackIsStop = kind == 'H';
            string prefix = !accepted ? "NAK " : kind == 'H' ? "STOPPED " : kind == 'G' ? "RESUMED " : "RETURNING ";
            ack = prefix + id.ToString("X2", CultureInfo.InvariantCulture);
            pending[(int)Report.Ack] = true;
        }

        // ---------------- 상태 ----------------
        bool Permitted { get { return HeardPermit && Now - lastPermit < PermitTimeoutMs; } }
        bool PhoneFresh { get { return phoneHeard && Now - lastPhone < PermitTimeoutMs; } }
        bool IsMoving { get { return Array.IndexOf(Moving, State) >= 0; } }

    }
}
