// 지게차 펌웨어(Forklift)가 보내는 줄을 해석한다.
// 휴대폰 앱(final_phone_app_android)의 CenterMessage / ControllerState / LineReading / LineAssembler를 그대로 옮겼다.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;

namespace ForkliftPc
{
    enum MsgType
    {
        SelectLoad, SelectUnload, Empty, Busy, Job, JobRunning, State, Emergency, LineLost, LineSample, SideSample,
        Selection, Occupancy, Link, LinkDetail, Readiness, JobNone, EmergencyClear, Recovery,
        StartCalibration, StartCalibrationFailure, StopCause, Unknown
    }

    static class Cells
    {
        public const string Load = "123456";    // 1-3 = 2층, 4-6 = 1층
        public const string Unload = "ABCDEF";  // A-C = 2층, D-F = 1층
        public static bool IsLoad(char c) { return Load.IndexOf(c) >= 0; }
        public static bool IsUnload(char c) { return Unload.IndexOf(c) >= 0; }
    }

    sealed class CenterMessage
    {
        public readonly MsgType Type;
        public readonly string Raw;
        public readonly char LoadCell;
        public readonly char UnloadCell;
        public readonly string StateName;

        static readonly Regex Emergency = new Regex("^EMERGENCY [RSALTNBC] [0-9A-F]{2}$");
        static readonly Regex StopWhy = new Regex("^STOP WHY [0-9A-F]{2} [0-9A-F]{2}$");
        static readonly Regex CalSetup = new Regex("^CAL SETUP (WHITE|LINE|READING [WB]|READY)$");
        static readonly Regex Occupancy = new Regex("^OCC [01?]{6} [01?]{6}$");
        static readonly Regex Check = new Regex("^CHECK [0-9A-F]{4} [1-6][A-F]$");
        static readonly Regex Select = new Regex("^SELECT [-1-6][-A-F]$");
        static readonly Regex LineSample = new Regex("^LINE [0-9]{4}/[0-9]{4}/[0-9]{4}$");
        static readonly Regex SideSample = new Regex("^IR [MXSF-] [01?]{2} [0-9]{4}/[0-9]{4}$");

        CenterMessage(MsgType type, string raw, char load, char unload, string stateName)
        {
            Type = type; Raw = raw; LoadCell = load; UnloadCell = unload; StateName = stateName;
        }

        static CenterMessage Simple(MsgType type, string text) { return new CenterMessage(type, text, '\0', '\0', ""); }

        public static CenterMessage Parse(string line)
        {
            string text = line == null ? "" : line.Trim();
            CenterMessage fixedMessage = ParseFixed(text);
            if (fixedMessage != null) return fixedMessage;
            CenterMessage cell = ParseCell(text);
            if (cell != null) return cell;
            if (text.StartsWith("JOB ") && text.Length == 7 && text[5] == '>' && Cells.IsLoad(text[4]) && Cells.IsUnload(text[6]))
                return new CenterMessage(MsgType.Job, text, text[4], text[6], "");
            if (text.StartsWith("ST ") && text.Length > 3)
                return new CenterMessage(MsgType.State, text, '\0', '\0', text.Substring(3));
            return Simple(MsgType.Unknown, text);
        }

        static CenterMessage ParseFixed(string text)
        {
            if (Emergency.IsMatch(text)) return Simple(MsgType.Emergency, text);
            if (text == "EM CLEAR") return Simple(MsgType.EmergencyClear, text);
            if (StopWhy.IsMatch(text)) return Simple(MsgType.StopCause, text);
            if (text == "LINK OK" || text == "LINK LOST") return Simple(MsgType.Link, text);
            if (text == "LINK PHONE LOST" || text == "LINK FORKLIFT LOST" || text == "LINK BOTH LOST")
                return Simple(MsgType.LinkDetail, text);
            if (text == "READY" || text == "NEED INIT" || text == "NOT READY") return Simple(MsgType.Readiness, text);
            if (CalSetup.IsMatch(text)) return Simple(MsgType.StartCalibration, text);
            if (text.StartsWith("CAL FAIL ")) return Simple(MsgType.StartCalibrationFailure, text);
            if (Occupancy.IsMatch(text)) return Simple(MsgType.Occupancy, text);
            if (text == "JOB NONE") return Simple(MsgType.JobNone, text);
            if (Check.IsMatch(text) || text == "CHECK CLEAR" || text == "JOB UNKNOWN" || text == "STORAGE ERROR")
                return Simple(MsgType.Recovery, text);
            if (Select.IsMatch(text))
            {
                char load = text[7], unload = text[8];
                return new CenterMessage(MsgType.Selection, text, load == '-' ? '\0' : load, unload == '-' ? '\0' : unload, "");
            }
            if (text == "EMERGENCY") return Simple(MsgType.Emergency, text);
            if (text == "LINE LOST") return Simple(MsgType.LineLost, text);
            if (LineSample.IsMatch(text)) return Simple(MsgType.LineSample, text);
            if (SideSample.IsMatch(text)) return Simple(MsgType.SideSample, text);
            if (text == "JOB RUNNING") return Simple(MsgType.JobRunning, text);
            return null;
        }

        static CenterMessage ParseCell(string text)
        {
            char c;
            if (OneChar(text, "SEL LOAD ", out c) && Cells.IsLoad(c)) return new CenterMessage(MsgType.SelectLoad, text, c, '\0', "");
            if (OneChar(text, "SEL UNLOAD ", out c) && Cells.IsUnload(c)) return new CenterMessage(MsgType.SelectUnload, text, '\0', c, "");
            if (OneChar(text, "EMPTY ", out c) && Cells.IsLoad(c)) return new CenterMessage(MsgType.Empty, text, c, '\0', "");
            if (OneChar(text, "BUSY ", out c) && Cells.IsUnload(c)) return new CenterMessage(MsgType.Busy, text, '\0', c, "");
            return null;
        }

        static bool OneChar(string text, string prefix, out char c)
        {
            c = '\0';
            if (!text.StartsWith(prefix) || text.Length != prefix.Length + 1) return false;
            c = text[prefix.Length];
            return true;
        }
    }

    /// <summary>"LINE 0123/0456/0789" 또는 "POS 0123/0456/0789 3B".</summary>
    sealed class LineReading
    {
        static readonly Regex Message = new Regex(
            "^(LINE|POS) ([0-9]{4}|----)/([0-9]{4}|----)/([0-9]{4}|----)( [0-9]+[UFB])?$");
        public readonly int Left, Center, Right;
        public readonly bool Position;

        LineReading(int left, int center, int right, bool position)
        {
            Left = left; Center = center; Right = right; Position = position;
        }

        public static LineReading Parse(string line)
        {
            Match match = Message.Match(line);
            if (!match.Success) return null;
            bool hasSuffix = match.Groups[5].Success && match.Groups[5].Length > 0;
            if ((match.Groups[1].Value == "POS") != hasSuffix) return null;
            int left = Value(match.Groups[2].Value), center = Value(match.Groups[3].Value), right = Value(match.Groups[4].Value);
            if (left > 1023 || center > 1023 || right > 1023) return null;
            return new LineReading(left, center, right, hasSuffix);
        }

        static int Value(string token)
        {
            return token == "----" ? 1024 : int.Parse(token, CultureInfo.InvariantCulture);
        }
    }

    /// <summary>바이트 흐름을 '\n' 단위 줄로 나눈다. '\r'과 출력 불가 문자는 버리고 32자를 넘는 줄은 통째로 버린다.</summary>
    sealed class LineAssembler
    {
        const int MaxLineLength = 32;
        readonly StringBuilder buffer = new StringBuilder();
        bool overflowing;

        public void Feed(byte[] data, int length, List<string> lines)
        {
            for (int i = 0; i < length; i++)
            {
                char c = (char)data[i];
                if (c == '\n')
                {
                    string line = buffer.ToString().Trim();
                    buffer.Length = 0;
                    bool wasOverflowing = overflowing;
                    overflowing = false;
                    if (!wasOverflowing && line.Length > 0) lines.Add(line);
                    continue;
                }
                if (c < (char)0x20 || c > (char)0x7E || overflowing) continue;
                if (buffer.Length >= MaxLineLength)
                {
                    overflowing = true;
                    buffer.Length = 0;
                    continue;
                }
                buffer.Append(c);
            }
        }
    }

}
