using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace ForkliftPc
{
    sealed partial class MainForm
    {
        // ---------------- 기록 ----------------
        void OpenLog()
        {
            CloseLog();
            string[] folders = {
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "logs"),
                Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "지게차_기록")
            };
            foreach (string folder in folders)
            {
                try
                {
                    Directory.CreateDirectory(folder);
                    string path = Path.Combine(folder, "forklift_" + DateTime.Now.ToString("yyyyMMdd_HHmmss", CultureInfo.InvariantCulture) + ".log");
                    logFile = new StreamWriter(path, false, new UTF8Encoding(true));
                    logFile.AutoFlush = true;
                    logPath = path;
                    logFileLabel.Text = "기록 파일: " + Path.GetFileName(path) + "\n(" + folder + ")";
                    return;
                }
                catch (Exception) { }
            }
            logFileLabel.Text = "기록 파일을 만들지 못했습니다.";
        }

        void CloseLog()
        {
            if (logFile == null) return;
            try { logFile.Close(); } catch (Exception) { }
            logFile = null;
        }

        void OpenLogFolder()
        {
            string folder = logPath.Length > 0 ? Path.GetDirectoryName(logPath) : Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "logs");
            try
            {
                Directory.CreateDirectory(folder);
                Process.Start("explorer.exe", "\"" + folder + "\"");
            }
            catch (Exception) { }
        }

        static string Stamp() { return DateTime.Now.ToString("HH:mm:ss.fff", CultureInfo.InvariantCulture); }

        void WriteLog(string text)
        {
            WriteFile(text);
            AddScreenLog(text);
        }

        void WriteFile(string text)
        {
            if (logFile == null) return;
            try { logFile.WriteLine(Stamp() + "  " + text); } catch (Exception) { }
        }

        void AddScreenLog(string text)
        {
            logList.BeginUpdate();
            logList.Items.Add(Stamp() + "  " + text);
            while (logList.Items.Count > 1500) logList.Items.RemoveAt(0);
            logList.TopIndex = Math.Max(0, logList.Items.Count - 1);
            logList.EndUpdate();
        }

        // ---------------- 절전 막기 ----------------
        [DllImport("kernel32.dll")]
        static extern uint SetThreadExecutionState(uint flags);
        const uint EsContinuous = 0x80000000, EsSystemRequired = 0x00000001, EsDisplayRequired = 0x00000002;

        void KeepAwake(bool enable)
        {
            if (enable == keepingAwake) return;
            keepingAwake = enable;
            try { SetThreadExecutionState(enable ? EsContinuous | EsSystemRequired | EsDisplayRequired : EsContinuous); }
            catch (Exception) { }
        }
    }
}
