// 노트북용 지게차 조종 화면. 휴대폰 앱과 같은 명령·같은 판단을 쓰고, 창이 뒤에 있어도 허가 신호가 계속 나간다.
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
    static class Program
    {
        [DllImport("user32.dll")]
        static extern bool SetProcessDPIAware();

        [STAThread]
        static void Main(string[] args)
        {
            try { SetProcessDPIAware(); } catch (Exception) { }
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm(Options.Parse(args)));
        }
    }

    sealed class Options
    {
        public int SimPort = -1;          // --sim [포트]: 시험용 가짜 지게차(TCP) 항목을 목록에 넣는다
        public string ConnectTarget;      // --connect COM5 / tcp:5555: 켜자마자 연결
        public string ShotPath;           // --shot 파일.png 밀리초: 화면을 그림으로 저장하고 끝낸다(점검용)
        public int ShotDelay = 3000;
        public bool KeyTest;              // --keytest: 촬영 1초 전에 체크박스에 초점을 두고 스페이스를 보낸다(점검용)

        public static Options Parse(string[] args)
        {
            Options options = new Options();
            for (int i = 0; i < args.Length; i++)
            {
                int number;
                switch (args[i])
                {
                    case "--sim":
                        options.SimPort = 5555;
                        if (i + 1 < args.Length && int.TryParse(args[i + 1], out number)) { options.SimPort = number; i++; }
                        break;
                    case "--connect":
                        if (i + 1 < args.Length) options.ConnectTarget = args[++i];
                        break;
                    case "--keytest":
                        options.KeyTest = true;
                        break;
                    case "--shot":
                        if (i + 1 < args.Length) options.ShotPath = args[++i];
                        if (i + 1 < args.Length && int.TryParse(args[i + 1], out number)) { options.ShotDelay = number; i++; }
                        break;
                }
            }
            return options;
        }
    }

    /// <summary>키보드 초점을 받지 않는 버튼: 스페이스·엔터가 엉뚱한 버튼을 누르지 않게 한다.</summary>
    sealed class PadButton : Button
    {
        public PadButton()
        {
            SetStyle(ControlStyles.Selectable, false);
            TabStop = false;
            FlatStyle = FlatStyle.Flat;
            FlatAppearance.BorderSize = 1;
            FlatAppearance.BorderColor = Color.FromArgb(0xC9, 0xD1, 0xD9);
            UseVisualStyleBackColor = false;
            BackColor = Color.White;
            Cursor = Cursors.Hand;
        }
    }

    sealed partial class MainForm : Form
    {
        static readonly Color Page = Color.FromArgb(0xF3, 0xF5, 0xF7);
        static readonly Color Ink = Color.FromArgb(0x1F, 0x23, 0x28);
        static readonly Color Muted = Color.FromArgb(0x65, 0x6D, 0x76);
        static readonly Color Accent = Color.FromArgb(0x0B, 0x5C, 0xD5);
        static readonly Color Positive = Color.FromArgb(0x1A, 0x7F, 0x37);
        static readonly Color Danger = Color.FromArgb(0xC9, 0x1D, 0x2A);
        static readonly Color DangerOff = Color.FromArgb(0xE8, 0xB4, 0xB8);
        static readonly Color Off = Color.FromArgb(0xE4, 0xE8, 0xEC);
        static readonly Color EmergencyBack = Color.FromArgb(0xFF, 0xE1, 0xDE);
        static readonly Color EmergencyInk = Color.FromArgb(0x86, 0x18, 0x1D);
        static readonly Color WarningBack = Color.FromArgb(0xFF, 0xF1, 0xC6);
        static readonly Color WarningInk = Color.FromArgb(0x6B, 0x4A, 0x00);
        const string FontName = "맑은 고딕";

        readonly Options options;
        readonly Controller ctl = new Controller();
        readonly System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer();
        readonly Dictionary<Control, bool> shown = new Dictionary<Control, bool>();

        ComboBox portBox;
        Button refreshButton, connectButton, stopButton, startButton, lowerButton, readyButton;
        Button continueButton, returnButton, checkConfirm, openLogButton;
        Label connLabel, connDetail, banner, statusLabel, jobLabel, detailLabel, noticeLabel;
        Label lineLabel, irLabel, logFileLabel, prepHint;
        Panel prepPanel, recoveryPanel;
        GroupBox checkPanel;
        RadioButton[] checkOptions = new RadioButton[4];
        ComboBox checkLoadBox, checkUnloadBox;
        Label checkLoadLabel, checkUnloadLabel;
        Button[] loadButtons = new Button[6], unloadButtons = new Button[6];
        CheckBox irCheck, lineCheck;
        ListBox logList;

        StreamWriter logFile;
        string logPath = "";
        int connectGeneration;
        string lastStatus = "", lastBanner = "", lastRecovery = null;
        readonly Dictionary<string, string> lastShown = new Dictionary<string, string>();
        readonly Dictionary<string, long> lastShownAt = new Dictionary<string, long>();
        string notice = "";
        long noticeAt = -1;
        bool keepingAwake;

        public MainForm(Options options)
        {
            this.options = options;
            SuspendLayout();
            AutoScaleDimensions = new SizeF(96F, 96F);
            AutoScaleMode = AutoScaleMode.Dpi;
            Text = "지게차 PC 조종";
            Font = new Font(FontName, 10F);
            BackColor = Page;
            ForeColor = Ink;
            ClientSize = new Size(1000, 610);
            MinimumSize = new Size(860, 480);
            KeyPreview = true;
            StartPosition = FormStartPosition.CenterScreen;
            BuildLayout();
            ResumeLayout(false);
            PerformLayout();

            ctl.Logged += delegate (string text) { WriteLog(text); };
            ctl.Noticed += delegate (string text)
            {
                notice = text;
                noticeAt = Clock.Ms;
                WriteLog("[알림] " + text);
            };
            timer.Interval = 30;
            timer.Tick += delegate { OnTick(); };
            Load += delegate { OnLoaded(); };
            FormClosing += OnClosingForm;
            Deactivate += delegate
            {
                ctl.EndLower();
                ctl.EndHold();
            };
        }

        // ---------------- 화면 만들기 ----------------
        static Label MakeLabel(string text, float size, FontStyle style, Color color)
        {
            Label label = new Label();
            label.Text = text;
            label.Font = new Font(FontName, size, style);
            label.ForeColor = color;
            label.BackColor = Color.Transparent;
            label.AutoSize = false;
            return label;
        }

        static Button MakeButton(string text, float size, FontStyle style)
        {
            PadButton button = new PadButton();
            button.Text = text;
            button.Font = new Font(FontName, size, style);
            return button;
        }

    }
}
