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
        void BuildLayout()
        {
            const int leftWidth = 580;
            FlowLayoutPanel left = new FlowLayoutPanel();
            left.FlowDirection = FlowDirection.TopDown;
            left.WrapContents = false;
            left.AutoScroll = true;
            left.Location = new Point(12, 10);
            left.Size = new Size(leftWidth + 20, 590);
            left.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left;
            Controls.Add(left);

            // 연결
            Panel conn = new Panel();
            conn.Size = new Size(leftWidth, 62);
            conn.Margin = new Padding(0, 0, 0, 6);
            portBox = new ComboBox();
            portBox.DropDownStyle = ComboBoxStyle.DropDownList;
            portBox.Location = new Point(0, 1);
            portBox.Size = new Size(392, 28);
            conn.Controls.Add(portBox);
            refreshButton = MakeButton("새로고침", 9.5F, FontStyle.Regular);
            refreshButton.Location = new Point(398, 0);
            refreshButton.Size = new Size(80, 29);
            refreshButton.Click += delegate { RefreshPorts(); };
            conn.Controls.Add(refreshButton);
            connectButton = MakeButton("연결", 10F, FontStyle.Bold);
            connectButton.Location = new Point(484, 0);
            connectButton.Size = new Size(96, 29);
            connectButton.Click += delegate { OnConnectClicked(); };
            conn.Controls.Add(connectButton);
            connLabel = MakeLabel("연결 안 됨", 10F, FontStyle.Bold, Muted);
            connLabel.Location = new Point(0, 36);
            connLabel.Size = new Size(110, 24);
            conn.Controls.Add(connLabel);
            connDetail = MakeLabel("블루투스 '보내는 포트'를 고르세요. 휴대폰 앱 연결은 먼저 끊어 주세요.", 9F, FontStyle.Regular, Muted);
            connDetail.Location = new Point(112, 37);
            connDetail.Size = new Size(468, 22);
            conn.Controls.Add(connDetail);
            left.Controls.Add(conn);

            // 경고 띠
            banner = MakeLabel("", 10.5F, FontStyle.Bold, EmergencyInk);
            banner.AutoSize = true;
            banner.MaximumSize = new Size(leftWidth, 0);
            banner.MinimumSize = new Size(leftWidth, 0);
            banner.Padding = new Padding(10, 8, 10, 8);
            banner.Margin = new Padding(0, 0, 0, 6);
            left.Controls.Add(banner);

            // 상태
            Panel status = new Panel();
            status.Size = new Size(leftWidth, 82);
            status.Margin = new Padding(0, 0, 0, 4);
            statusLabel = MakeLabel("지게차를 연결하세요", 17F, FontStyle.Bold, Ink);
            statusLabel.Location = new Point(0, 0);
            statusLabel.Size = new Size(leftWidth, 36);
            status.Controls.Add(statusLabel);
            jobLabel = MakeLabel("", 11F, FontStyle.Regular, Ink);
            jobLabel.Location = new Point(0, 36);
            jobLabel.Size = new Size(leftWidth, 24);
            status.Controls.Add(jobLabel);
            detailLabel = MakeLabel("", 9F, FontStyle.Regular, Muted);
            detailLabel.Location = new Point(0, 60);
            detailLabel.Size = new Size(leftWidth, 20);
            status.Controls.Add(detailLabel);
            left.Controls.Add(status);

            noticeLabel = MakeLabel("", 9.5F, FontStyle.Regular, WarningInk);
            noticeLabel.AutoSize = true;
            noticeLabel.MaximumSize = new Size(leftWidth, 0);
            noticeLabel.MinimumSize = new Size(leftWidth, 0);
            noticeLabel.Padding = new Padding(8, 5, 8, 5);
            noticeLabel.BackColor = WarningBack;
            noticeLabel.Margin = new Padding(0, 0, 0, 6);
            left.Controls.Add(noticeLabel);

            // 칸 선택
            Panel cells = new Panel();
            cells.Size = new Size(leftWidth, 152);
            cells.Margin = new Padding(0, 0, 0, 6);
            cells.Controls.Add(BuildCellGroup("상차 위치", Cells.Load, loadButtons, 0));
            cells.Controls.Add(BuildCellGroup("하차 위치", Cells.Unload, unloadButtons, 292));
            left.Controls.Add(cells);

            startButton = MakeButton("작업 시작", 14F, FontStyle.Bold);
            startButton.Size = new Size(leftWidth, 50);
            startButton.Margin = new Padding(0, 0, 0, 8);
            startButton.Click += delegate { ctl.Start(); };
            left.Controls.Add(startButton);

            // 출발 준비
            prepPanel = new Panel();
            prepPanel.Size = new Size(leftWidth, 108);
            prepPanel.Margin = new Padding(0, 0, 0, 8);
            prepHint = MakeLabel("포크를 바닥까지 내리세요. 지게차 앞이 지도 기준 왼쪽을 향하도록 세 센서를 검정 출발 표식 위에 놓으세요.",
                9.5F, FontStyle.Regular, Ink);
            prepHint.Location = new Point(0, 0);
            prepHint.Size = new Size(leftWidth, 42);
            prepPanel.Controls.Add(prepHint);
            lowerButton = MakeButton("포크 내림 (누르고 있기)", 11F, FontStyle.Bold);
            lowerButton.Location = new Point(0, 46);
            lowerButton.Size = new Size(286, 58);
            lowerButton.MouseDown += delegate (object s, MouseEventArgs e) { if (e.Button == MouseButtons.Left) ctl.BeginLower(); };
            lowerButton.MouseUp += delegate { ctl.EndLower(); };
            lowerButton.MouseLeave += delegate { ctl.EndLower(); };
            lowerButton.MouseCaptureChanged += delegate { if (!lowerButton.Capture) ctl.EndLower(); };
            prepPanel.Controls.Add(lowerButton);
            readyButton = MakeButton("준비 완료", 11F, FontStyle.Bold);
            readyButton.Location = new Point(294, 46);
            readyButton.Size = new Size(286, 58);
            readyButton.Click += delegate { ctl.Ready(); };
            prepPanel.Controls.Add(readyButton);
            left.Controls.Add(prepPanel);

            // 계속 / 복귀
            recoveryPanel = new Panel();
            recoveryPanel.Size = new Size(leftWidth, 58);
            recoveryPanel.Margin = new Padding(0, 0, 0, 8);
            continueButton = MakeButton("계속 진행 (1초 누르기)", 11F, FontStyle.Bold);
            continueButton.Location = new Point(0, 0);
            continueButton.Size = new Size(286, 56);
            BindHold(continueButton, 'G');
            recoveryPanel.Controls.Add(continueButton);
            returnButton = MakeButton("복귀 (1초 누르기)", 11F, FontStyle.Bold);
            returnButton.Location = new Point(294, 0);
            returnButton.Size = new Size(286, 56);
            BindHold(returnButton, 'X');
            recoveryPanel.Controls.Add(returnButton);
            left.Controls.Add(recoveryPanel);

            // 화물 위치 확인
            checkPanel = new GroupBox();
            checkPanel.Text = "화물 위치 확인 — 포크를 비운 뒤 화물 위치를 선택하세요";
            checkPanel.Size = new Size(leftWidth, 132);
            checkPanel.Margin = new Padding(0, 0, 0, 8);
            for (int i = 0; i < 4; i++)
            {
                RadioButton option = new RadioButton();
                option.Location = new Point(12, 22 + i * 26);
                option.Size = new Size(i < 3 ? 440 : 150, 24);
                option.CheckedChanged += delegate { UpdateCheckControls(); };
                checkOptions[i] = option;
                checkPanel.Controls.Add(option);
            }
            checkLoadLabel = MakeLabel("상차", 9.5F, FontStyle.Regular, Ink);
            checkLoadLabel.Location = new Point(164, 101);
            checkLoadLabel.Size = new Size(54, 22);
            checkPanel.Controls.Add(checkLoadLabel);
            checkLoadBox = CellStateBox(new Point(218, 98));
            checkPanel.Controls.Add(checkLoadBox);
            checkUnloadLabel = MakeLabel("하차", 9.5F, FontStyle.Regular, Ink);
            checkUnloadLabel.Location = new Point(334, 101);
            checkUnloadLabel.Size = new Size(54, 22);
            checkPanel.Controls.Add(checkUnloadLabel);
            checkUnloadBox = CellStateBox(new Point(388, 98));
            checkPanel.Controls.Add(checkUnloadBox);
            checkConfirm = MakeButton("확인", 11F, FontStyle.Bold);
            checkConfirm.Location = new Point(460, 22);
            checkConfirm.Size = new Size(108, 70);
            checkConfirm.Click += delegate { OnCheckConfirm(); };
            checkPanel.Controls.Add(checkConfirm);
            left.Controls.Add(checkPanel);

            // 오른쪽: 비상 정지, 센서, 기록
            int rx = leftWidth + 40;
            int rw = 1000 - rx - 12;
            stopButton = MakeButton("비상 정지", 20F, FontStyle.Bold);
            stopButton.Location = new Point(rx, 10);
            stopButton.Size = new Size(rw, 112);
            stopButton.ForeColor = Color.White;
            stopButton.FlatAppearance.BorderSize = 0;
            stopButton.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            stopButton.MouseDown += delegate (object s, MouseEventArgs e) { if (e.Button == MouseButtons.Left) TryStop(); };
            Controls.Add(stopButton);

            Label stopKeys = MakeLabel("키보드: Esc 또는 스페이스 = 비상 정지 (이 창이 앞에 있을 때)", 8.5F, FontStyle.Regular, Muted);
            stopKeys.Location = new Point(rx, 124);
            stopKeys.Size = new Size(rw, 18);
            stopKeys.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            Controls.Add(stopKeys);

            lineLabel = MakeLabel("라인 센서 L / C / R: —", 9.5F, FontStyle.Regular, Ink);
            lineLabel.Location = new Point(rx, 148);
            lineLabel.Size = new Size(rw, 40);
            lineLabel.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            Controls.Add(lineLabel);

            irCheck = new CheckBox();
            irCheck.Text = "전방 IR 보기";
            irCheck.Location = new Point(rx, 190);
            irCheck.Size = new Size(112, 24);
            irCheck.CheckedChanged += delegate { ctl.FrontIrEnabled = irCheck.Checked; };
            Controls.Add(irCheck);
            irLabel = MakeLabel("", 9.5F, FontStyle.Bold, Ink);
            irLabel.Location = new Point(rx + 116, 192);
            irLabel.Size = new Size(rw - 116, 22);
            irLabel.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            Controls.Add(irLabel);

            Label logTitle = MakeLabel("통신 기록", 10F, FontStyle.Bold, Ink);
            logTitle.Location = new Point(rx, 222);
            logTitle.Size = new Size(120, 22);
            Controls.Add(logTitle);
            lineCheck = new CheckBox();
            lineCheck.Text = "LINE 값도 표시";
            lineCheck.Location = new Point(rx + rw - 128, 220);
            lineCheck.Size = new Size(128, 24);
            lineCheck.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            Controls.Add(lineCheck);

            logList = new ListBox();
            logList.Font = new Font("Consolas", 9F);
            logList.Location = new Point(rx, 246);
            logList.Size = new Size(rw, 318);
            logList.IntegralHeight = false;
            logList.HorizontalScrollbar = true;
            logList.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            Controls.Add(logList);

            logFileLabel = MakeLabel("기록 파일: 연결하면 만들어집니다.", 8.5F, FontStyle.Regular, Muted);
            logFileLabel.Location = new Point(rx, 572);
            logFileLabel.Size = new Size(rw - 96, 32);
            logFileLabel.Anchor = AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            Controls.Add(logFileLabel);
            openLogButton = MakeButton("폴더 열기", 9F, FontStyle.Regular);
            openLogButton.Location = new Point(rx + rw - 90, 572);
            openLogButton.Size = new Size(90, 28);
            openLogButton.Anchor = AnchorStyles.Bottom | AnchorStyles.Right;
            openLogButton.Click += delegate { OpenLogFolder(); };
            Controls.Add(openLogButton);
        }

    }
}
