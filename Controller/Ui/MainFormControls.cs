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
        GroupBox BuildCellGroup(string title, string cells, Button[] buttons, int x)
        {
            GroupBox group = new GroupBox();
            group.Text = title;
            group.Location = new Point(x, 0);
            group.Size = new Size(288, 150);
            for (int row = 0; row < 2; row++)
            {
                Label floor = MakeLabel(row == 0 ? "2층" : "1층", 9.5F, FontStyle.Bold, Muted);
                floor.Location = new Point(6, 42 + row * 58);
                floor.Size = new Size(32, 22);
                group.Controls.Add(floor);
                for (int column = 0; column < 3; column++)
                {
                    int index = row * 3 + column;
                    char cell = cells[index];
                    Button button = MakeButton(cell.ToString(), 9.5F, FontStyle.Bold);
                    button.Padding = new Padding(0);
                    button.Location = new Point(38 + column * 82, 22 + row * 60);
                    button.Size = new Size(80, 54);
                    button.Click += delegate { ctl.SelectCell(cell); };
                    buttons[index] = button;
                    group.Controls.Add(button);
                }
            }
            return group;
        }

        static ComboBox CellStateBox(Point location)
        {
            ComboBox box = new ComboBox();
            box.DropDownStyle = ComboBoxStyle.DropDownList;
            box.Items.Add("화물 있음");
            box.Items.Add("비어 있음");
            box.Location = location;
            box.Size = new Size(108, 26);
            return box;
        }

        void BindHold(Button button, char action)
        {
            button.MouseDown += delegate (object s, MouseEventArgs e) { if (e.Button == MouseButtons.Left) ctl.BeginHold(action); };
            button.MouseUp += delegate { ctl.EndHold(); };
            button.MouseLeave += delegate { ctl.EndHold(); };
            button.MouseCaptureChanged += delegate { if (!button.Capture) ctl.EndHold(); };
        }

        // ---------------- 시작 / 종료 ----------------
        void OnLoaded()
        {
            Rectangle area = Screen.FromControl(this).WorkingArea;
            if (Width > area.Width || Height > area.Height) WindowState = FormWindowState.Maximized;
            if (options.ShotPath != null)
            {
                StartPosition = FormStartPosition.Manual;
                Location = new Point(area.Right - 40, area.Bottom - 40);
                ShowInTaskbar = false;
                WindowState = FormWindowState.Normal;
            }
            RefreshPorts();
            timer.Start();
            if (options.ConnectTarget != null) Connect(options.ConnectTarget, options.ConnectTarget);
            if (options.ShotPath != null)
            {
                System.Windows.Forms.Timer shot = new System.Windows.Forms.Timer();
                shot.Interval = Math.Max(100, options.ShotDelay);
                shot.Tick += delegate
                {
                    shot.Stop();
                    SaveShot(options.ShotPath);
                    if (ctl.Connected) ctl.Detach("");
                    Environment.Exit(0);
                };
                shot.Start();
                if (options.KeyTest)
                {
                    System.Windows.Forms.Timer key = new System.Windows.Forms.Timer();
                    key.Interval = Math.Max(100, options.ShotDelay - 1000);
                    key.Tick += delegate
                    {
                        key.Stop();
                        irCheck.Focus();
                        PostMessage(irCheck.Handle, 0x0100, (IntPtr)0x20, IntPtr.Zero);   // WM_KEYDOWN, VK_SPACE
                        PostMessage(irCheck.Handle, 0x0101, (IntPtr)0x20, IntPtr.Zero);   // WM_KEYUP
                    };
                    key.Start();
                }
            }
        }

        [DllImport("user32.dll")]
        static extern bool PostMessage(IntPtr window, int message, IntPtr wParam, IntPtr lParam);

        void SaveShot(string path)
        {
            using (Bitmap image = new Bitmap(Width, Height))
            {
                DrawToBitmap(image, new Rectangle(0, 0, Width, Height));
                image.Save(path, System.Drawing.Imaging.ImageFormat.Png);
            }
        }

        void OnClosingForm(object sender, FormClosingEventArgs e)
        {
            if (ctl.Connected && options.ShotPath == null)
            {
                DialogResult answer = MessageBox.Show(this,
                    "지게차와 연결되어 있습니다.\n창을 닫으면 허가 신호가 끊겨 지게차가 '통신 중단'으로 정지합니다.\n닫을까요?",
                    "지게차 PC 조종", MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2);
                if (answer != DialogResult.Yes)
                {
                    e.Cancel = true;
                    return;
                }
            }
            timer.Stop();
            if (ctl.Connected) ctl.Detach("");
            KeepAwake(false);
            CloseLog();
        }

        protected override bool ProcessCmdKey(ref Message msg, Keys keyData)
        {
            if (keyData == Keys.Escape || keyData == Keys.Space)
            {
                TryStop();
                return true;
            }
            return base.ProcessCmdKey(ref msg, keyData);
        }

        void TryStop()
        {
            if (!ctl.CanStop) return;
            ctl.RequestStop();
            RefreshUi();
        }

        // ---------------- 연결 ----------------
    }
}
