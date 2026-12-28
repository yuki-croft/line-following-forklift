using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;

namespace ForkliftPc
{
    /// <summary>지게차가 보낸 줄로만 만든 화면 상태. 판단은 지게차가 하고 여기서는 따라 보여 준다.</summary>
    sealed class ControllerState
    {
        public enum StartCal { Unknown, White, ReadingWhite, Line, ReadingLine, Ready }

        public char SelectedLoad, SelectedUnload;
        public string JobText = "";
        public string StatusText = "";
        public string MotionState = "";
        public bool Emergency, LineLost, LinkOk, Ready, NeedsInit;
        bool modern;
        public string LinkDetail = "";
        public string EmergencyId = "", Recovery = "", LoadOccupancy = "??????", UnloadOccupancy = "??????";
        public char EmergencyReason;
        public int StopCause;
        public StartCal StartCalibration = StartCal.Unknown;
        public string StartCalibrationFailure = "";

        public bool JobActive { get { return JobText.Length > 0; } }
        public bool MeasuringStartCalibration
        {
            get { return StartCalibration == StartCal.ReadingWhite || StartCalibration == StartCal.ReadingLine; }
        }
        public bool IsReady
        {
            get { return Ready && LinkOk && !Emergency && Recovery.Length == 0 && !JobActive && !MeasuringStartCalibration; }
        }

        public void Reset()
        {
            SelectedLoad = SelectedUnload = '\0';
            JobText = StatusText = MotionState = "";
            Emergency = LineLost = false;
            modern = LinkOk = Ready = NeedsInit = false;
            LinkDetail = "";
            EmergencyId = Recovery = "";
            EmergencyReason = '\0';
            StopCause = 0;
            StartCalibration = StartCal.Unknown;
            StartCalibrationFailure = "";
            LoadOccupancy = UnloadOccupancy = "??????";
        }

        public void MarkCenterSilent()
        {
            LinkOk = Ready = false;
            LinkDetail = "";
        }

        public void Apply(CenterMessage message)
        {
            switch (message.Type)
            {
                case MsgType.SelectLoad: SelectedLoad = message.LoadCell; break;
                case MsgType.SelectUnload: SelectedUnload = message.UnloadCell; break;
                case MsgType.Job: JobText = message.LoadCell + ">" + message.UnloadCell; break;
                case MsgType.JobNone: JobText = ""; return;
                case MsgType.Selection:
                    SelectedLoad = message.LoadCell;
                    SelectedUnload = message.UnloadCell;
                    return;
                case MsgType.Occupancy:
                    LoadOccupancy = message.Raw.Substring(4, 6);
                    UnloadOccupancy = message.Raw.Substring(11, 6);
                    return;
                case MsgType.Link:
                    modern = true;
                    if (LinkOk) LinkDetail = "";
                    LinkOk = message.Raw == "LINK OK";
                    if (!LinkOk) Ready = false;
                    return;
                case MsgType.LinkDetail: LinkDetail = message.Raw; return;
                case MsgType.Readiness:
                    modern = true;
                    Ready = message.Raw == "READY";
                    NeedsInit = message.Raw == "NEED INIT";
                    return;
                case MsgType.StartCalibration:
                    switch (message.Raw)
                    {
                        case "CAL SETUP WHITE": StartCalibration = StartCal.White; break;
                        case "CAL SETUP LINE": StartCalibration = StartCal.Line; break;
                        case "CAL SETUP READING W": StartCalibration = StartCal.ReadingWhite; break;
                        case "CAL SETUP READING B": StartCalibration = StartCal.ReadingLine; break;
                        case "CAL SETUP READY": StartCalibration = StartCal.Ready; break;
                        default: return;
                    }
                    if (MeasuringStartCalibration || StartCalibration == StartCal.Ready) StartCalibrationFailure = "";
                    return;
                case MsgType.StartCalibrationFailure: StartCalibrationFailure = message.Raw; return;
                case MsgType.Recovery: Recovery = message.Raw == "CHECK CLEAR" ? "" : message.Raw; return;
                case MsgType.Emergency:
                    Emergency = true;
                    if (message.Raw.Length == 14)
                    {
                        string incident = message.Raw.Substring(12);
                        if (EmergencyId != incident) StopCause = 0;
                        EmergencyReason = message.Raw[10];
                        EmergencyId = incident;
                    }
                    break;
                case MsgType.EmergencyClear:
                    Emergency = false;
                    EmergencyReason = '\0';
                    EmergencyId = "";
                    StopCause = 0;
                    return;
                case MsgType.StopCause:
                    if (Emergency && EmergencyId == message.Raw.Substring(9, 2))
                        StopCause = int.Parse(message.Raw.Substring(12), NumberStyles.HexNumber, CultureInfo.InvariantCulture);
                    return;
                case MsgType.LineLost: LineLost = true; break;
                case MsgType.LineSample:
                case MsgType.SideSample:
                    return;
                case MsgType.State: ApplyState(message.StateName); break;
                default: break;
            }
            StatusText = message.Raw;
        }

        void ApplyState(string stateName)
        {
            MotionState = stateName;
            LineLost = false;
            if (modern) return;
            if (stateName != "WAIT" && stateName != "DONE") return;
            Emergency = false;
            if (JobActive)
            {
                SelectedLoad = SelectedUnload = '\0';
                JobText = "";
            }
        }
    }
}
