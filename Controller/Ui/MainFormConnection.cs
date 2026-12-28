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
        void RefreshPorts()
        {
            refreshButton.Enabled = false;
            string previous = portBox.SelectedItem is PortChoice ? ((PortChoice)portBox.SelectedItem).Target : null;
            Thread finder = new Thread(delegate ()
            {
                List<PortChoice> ports;
                try { ports = PortFinder.Find(); }
                catch (Exception) { ports = new List<PortChoice>(); }
                try { BeginInvoke((MethodInvoker)delegate { FillPorts(ports, previous); }); }
                catch (Exception) { }
            });
            finder.IsBackground = true;
            finder.Start();
        }

        void FillPorts(List<PortChoice> ports, string previous)
        {
            refreshButton.Enabled = true;
            if (options.SimPort > 0)
            {
                PortChoice sim = new PortChoice();
                sim.Target = "tcp:" + options.SimPort;
                sim.Label = "tcp:" + options.SimPort + " · 시험용 가짜 지게차";
                sim.Recommended = true;
                ports.Insert(0, sim);
            }
            portBox.BeginUpdate();
            portBox.Items.Clear();
            int select = -1;
            for (int i = 0; i < ports.Count; i++)
            {
                portBox.Items.Add(ports[i]);
                if (previous != null && ports[i].Target == previous) select = i;
            }
            if (select < 0 && ports.Count > 0) select = 0;
            portBox.SelectedIndex = select;
            portBox.EndUpdate();
            if (ports.Count == 0 && !ctl.Connected)
                connDetail.Text = "COM 포트가 없습니다. Windows 설정 > 블루투스에서 지게차 모듈을 먼저 등록하세요.";
        }

        void OnConnectClicked()
        {
            if (ctl.Connected || ctl.Connecting)
            {
                if (ctl.Connected && ctl.State.JobActive)
                {
                    DialogResult answer = MessageBox.Show(this,
                        "작업 중입니다. 연결을 끊으면 지게차가 '통신 중단'으로 정지합니다.\n끊을까요?",
                        "지게차 PC 조종", MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2);
                    if (answer != DialogResult.Yes) return;
                }
                ++connectGeneration;
                if (ctl.Connected) ctl.Detach("사용자가 연결을 끊었습니다.");
                else
                {
                    ctl.ConnectFailed();
                    WriteLog("연결 취소");
                }
                KeepAwake(false);
                return;
            }
            PortChoice choice = portBox.SelectedItem as PortChoice;
            if (choice == null)
            {
                MessageBox.Show(this, "연결할 포트를 고르세요.", "지게차 PC 조종");
                return;
            }
            Connect(choice.Target, choice.Label);
        }

        void Connect(string target, string label)
        {
            int generation = ++connectGeneration;
            ctl.BeginConnecting();
            lastShown.Clear();
            lastShownAt.Clear();
            OpenLog();
            WriteLog("연결 시도: " + label);
            Thread opener = new Thread(delegate ()
            {
                Link link = null;
                string error = null;
                try
                {
                    if (target.StartsWith("tcp:"))
                        link = new TcpLink("127.0.0.1", int.Parse(target.Substring(4), CultureInfo.InvariantCulture));
                    else
                        link = new SerialLink(target);
                }
                catch (Exception e) { error = e.Message; }
                try
                {
                    BeginInvoke((MethodInvoker)delegate
                    {
                        if (generation != connectGeneration || !ctl.Connecting)
                        {
                            if (link != null) link.Close();
                            return;
                        }
                        if (link == null)
                        {
                            ctl.ConnectFailed();
                            WriteLog("연결 실패: " + error);
                            ShowNotice("연결하지 못했습니다: " + error + "\n지게차 전원, 블루투스 등록, 휴대폰 앱 연결 해제를 확인하세요.");
                            return;
                        }
                        ctl.Attach(link, target);
                        WriteLog("연결됨: " + label);
                        KeepAwake(true);
                    });
                }
                catch (Exception)
                {
                    if (link != null) link.Close();
                }
            });
            opener.IsBackground = true;
            opener.Start();
        }

        // ---------------- 주기 처리 ----------------
        void OnTick()
        {
            Link link = ctl.Link;
            if (link != null)
            {
                string line;
                int count = 0;
                while (count < 200 && link.Lines.TryDequeue(out line))
                {
                    ++count;
                    HandleLine(line);
                }
                if (link.Failure != null && ctl.Connected)
                {
                    string reason = link.Failure;
                    ctl.Detach(reason);
                    KeepAwake(false);
                    ShowNotice("연결이 끊겼습니다: " + reason);
                }
            }
            ctl.Tick();
            RefreshUi();
        }

        void HandleLine(string line)
        {
            bool sample = line.StartsWith("LINE ") && line != "LINE LOST";
            bool ir = line.StartsWith("IR ");
            WriteFile("< " + line);   // 파일에는 모두 남긴다(영상과 시각 맞추기용)
            if (!(sample && !lineCheck.Checked) && !ir && !RepeatedState(line)) AddScreenLog("< " + line);
            ctl.OnLine(line);
        }

        static readonly string[] StatePrefixes = {
            "STOP WHY", "CHECK", "STORAGE ERROR", "OCC", "JOB", "SELECT", "ZONE", "ST ", "CAL SETUP", "LINK PHONE LOST"
        };

        /// <summary>지게차가 1~3초마다 다시 보내는 상태 줄은 값이 바뀌었을 때만(또는 30초마다) 화면 기록에 보인다.</summary>
        bool RepeatedState(string line)
        {
            string key = null;
            if (line == "READY" || line == "NEED INIT" || line == "NOT READY") key = "READY";
            else if (line == "EM CLEAR" || line.StartsWith("EMERGENCY")) key = "EM";
            else if (line == "LINK OK" || line == "LINK LOST") key = "LINK";
            else
            {
                foreach (string prefix in StatePrefixes)
                {
                    if (line.StartsWith(prefix)) { key = prefix; break; }
                }
            }
            if (key == null) return false;
            long now = Clock.Ms;
            string previous;
            long shownAt;
            if (lastShown.TryGetValue(key, out previous) && previous == line &&
                lastShownAt.TryGetValue(key, out shownAt) && now - shownAt < 30000) return true;
            lastShown[key] = line;
            lastShownAt[key] = now;
            return false;
        }

        void ShowNotice(string text)
        {
            notice = text;
            noticeAt = Clock.Ms;
        }

    }
}
