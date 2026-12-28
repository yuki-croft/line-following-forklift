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
        void RefreshUi()
        {
            ControllerState state = ctl.State;
            long now = Clock.Ms;

            // 연결
            bool online = ctl.Connected && state.LinkOk;
            SetText(connLabel, ctl.ConnectionText);
            SetColors(connLabel, Color.Transparent, online ? Positive : Muted);
            SetText(connectButton, ctl.Connected ? "연결 해제" : ctl.Connecting ? "연결 취소" : "연결");
            SetEnabled(portBox, !ctl.Connected && !ctl.Connecting);
            SetEnabled(refreshButton, !ctl.Connected && !ctl.Connecting);
            if (ctl.Connected)
            {
                Link link = ctl.Link;
                string beat = link == null ? "" : link.Permit ? " · 허가 신호 송신 중" : " · 허가 끊음(K) 송신 중";
                SetText(connDetail, ctl.DeviceName + beat);
            }
            else if (ctl.Connecting) SetText(connDetail, "블루투스 연결은 몇 초 걸릴 수 있습니다.");

            // 경고 띠
            BannerKind kind = ctl.BannerKind;
            string bannerText = ctl.BannerText;
            SetVisible(banner, kind != BannerKind.None && bannerText.Length > 0);
            SetText(banner, bannerText);
            if (kind == BannerKind.Emergency) SetColors(banner, EmergencyBack, EmergencyInk);
            else SetColors(banner, WarningBack, WarningInk);
            if (bannerText != lastBanner)
            {
                if (bannerText.Length > 0) WriteLog("[경고] " + bannerText.Replace("\n", " / "));
                lastBanner = bannerText;
            }

            // 상태
            string status = ctl.OperatorStatus;
            SetText(statusLabel, status);
            SetColors(statusLabel, Color.Transparent, state.Emergency || ctl.StopConfirmed ? Danger : Ink);
            if (status != lastStatus)
            {
                WriteLog("[상태] " + status);
                lastStatus = status;
            }
            string job = ctl.JobLine;
            SetText(jobLabel, job);
            SetText(detailLabel, DetailText());

            bool showNotice = notice.Length > 0 && noticeAt >= 0 && now - noticeAt < 8000;
            SetVisible(noticeLabel, showNotice);
            if (showNotice) SetText(noticeLabel, notice);

            // 칸
            bool ready = ctl.ReadyUi;
            UpdateCells(loadButtons, Cells.Load, state.LoadOccupancy, state.SelectedLoad, ready, '1');
            UpdateCells(unloadButtons, Cells.Unload, state.UnloadOccupancy, state.SelectedUnload, ready, '0');
            bool canStart = ctl.CanStart;
            SetEnabled(startButton, canStart);
            SetColors(startButton, canStart ? Positive : Off, canStart ? Color.White : Muted);

            // 비상 정지
            bool canStop = ctl.CanStop;
            SetText(stopButton, ctl.StopButtonText);
            SetEnabled(stopButton, canStop);
            SetColors(stopButton, canStop ? Danger : DangerOff, Color.White);

            // 준비
            SetVisible(prepPanel, ctl.PrepVisible);
            bool canPrepare = ctl.CanPrepare;
            SetEnabled(lowerButton, canPrepare);
            SetEnabled(readyButton, canPrepare && !ctl.Lowering);
            SetColors(lowerButton, ctl.Lowering ? Accent : Color.White, ctl.Lowering ? Color.White : Ink);
            SetText(lowerButton, ctl.Lowering ? "포크 내리는 중… (떼면 멈춤)" : "포크 내림 (누르고 있기)");
            SetColors(readyButton, Color.White, Ink);

            // 계속 / 복귀
            bool continueVisible = ctl.ContinueVisible, returnVisible = ctl.ReturnVisible;
            SetVisible(continueButton, continueVisible);
            SetVisible(returnButton, returnVisible);
            SetVisible(recoveryPanel, continueVisible || returnVisible);
            UpdateHoldButton(continueButton, 'G', "계속 진행 (1초 누르기)");
            UpdateHoldButton(returnButton, 'X', "복귀 (1초 누르기)");

            // 화물 위치 확인
            bool needsCheck = ctl.NeedsCheck;
            SetVisible(checkPanel, needsCheck);
            if (needsCheck && state.Recovery != lastRecovery)
            {
                lastRecovery = state.Recovery;
                char loadCell = state.Recovery[11], unloadCell = state.Recovery[12];
                checkOptions[0].Text = "상차 " + loadCell + "에 두었음 · 하차 칸은 비어 있음";
                checkOptions[1].Text = "하차 " + unloadCell + "에 두었음 · 상차 칸은 비어 있음";
                checkOptions[2].Text = "다른 곳에 두었음 · 두 칸 모두 비어 있음";
                checkOptions[3].Text = "두 칸을 각각 확인";
                checkLoadLabel.Text = "상차 " + loadCell;
                checkUnloadLabel.Text = "하차 " + unloadCell;
                foreach (RadioButton option in checkOptions) option.Checked = false;
                checkLoadBox.SelectedIndex = -1;
                checkUnloadBox.SelectedIndex = -1;
            }
            if (!needsCheck) lastRecovery = null;
            UpdateCheckControls();

            // 센서
            string lineText = "라인 센서 L / C / R: " + (ctl.LineValues.Length > 0 ? ctl.LineValues : "—");
            if (ctl.LineAt >= 0 && now - ctl.LineAt > 2500) lineText += string.Format(CultureInfo.InvariantCulture, "  ({0:0}초 전)", (now - ctl.LineAt) / 1000.0);
            if (ctl.PositionValues.Length > 0) lineText += "\n출발 위치 거부 때 값: " + ctl.PositionValues;
            SetText(lineLabel, lineText);
            string irText = "";
            if (irCheck.Checked)
            {
                if (!ctl.Connected) irText = "";
                else if (ctl.FrontIrAt < 0 || now - ctl.FrontIrAt > 1500) irText = ctl.FrontIrAt < 0 ? "측정값 대기 중" : "센서 응답 없음";
                else if (ctl.FrontIr == '0') irText = "물체 감지 (D9 LOW)";
                else if (ctl.FrontIr == '1') irText = "감지 없음 (D9 HIGH)";
                else irText = "센서 응답 없음";
            }
            SetText(irLabel, irText);
            SetColors(irLabel, Color.Transparent, ctl.FrontIr == '0' && irText.StartsWith("물체") ? Danger : Ink);
        }

        string DetailText()
        {
            ControllerState state = ctl.State;
            List<string> parts = new List<string>();
            if (state.MotionState.Length > 0) parts.Add("상태 " + state.MotionState);
            if (state.JobActive && ctl.Zone.Length > 0) parts.Add("구간 " + ctl.Zone + ZoneName(ctl.Zone));
            if (state.Emergency && state.EmergencyId.Length > 0)
            {
                string emergency = "비상 " + state.EmergencyReason + " #" + state.EmergencyId;
                if (state.StopCause != 0) emergency += " 원인 0x" + state.StopCause.ToString("X2", CultureInfo.InvariantCulture);
                parts.Add(emergency);
            }
            if (ctl.Connected && state.LinkOk)
                parts.Add(state.NeedsInit ? "NEED INIT" : state.Ready ? "READY" : "NOT READY");
            return string.Join(" · ", parts.ToArray());
        }

        static string ZoneName(string zone)
        {
            switch (zone)
            {
                case "0": return "(아래·출발)";
                case "1": return "(왼쪽·상차)";
                case "2": return "(위)";
                case "3": return "(오른쪽·하차)";
                default: return "";
            }
        }

        void UpdateCells(Button[] buttons, string cells, string occupancy, char selected, bool enabled, char available)
        {
            for (int i = 0; i < buttons.Length; i++)
            {
                char value = occupancy[i];
                bool usable = value == available;
                string description = value == '?' ? "확인 필요" : value == '1' ? "화물 있음" : "비어 있음";
                Button button = buttons[i];
                bool isSelected = cells[i] == selected;
                SetText(button, cells[i] + "\n" + description);
                SetEnabled(button, enabled && usable);
                if (isSelected) SetColors(button, Accent, Color.White);
                else if (enabled && usable) SetColors(button, Color.White, Ink);
                else SetColors(button, Off, Muted);
            }
        }

        void UpdateHoldButton(Button button, char action, string idleText)
        {
            bool holding = ctl.HoldingAction == action;
            string text = holding
                ? string.Format(CultureInfo.InvariantCulture, "{0} — {1:0.0}초 더", idleText.Substring(0, idleText.IndexOf(" (")), ctl.HoldRemaining / 1000.0)
                : idleText;
            SetText(button, text);
            SetColors(button, holding ? Accent : Color.White, holding ? Color.White : Ink);
            SetEnabled(button, ctl.ControlsAvailable);
        }

        void UpdateCheckControls()
        {
            bool each = checkOptions[3].Checked;
            SetEnabled(checkLoadBox, each);
            SetEnabled(checkUnloadBox, each);
            bool chosen = checkOptions[0].Checked || checkOptions[1].Checked || checkOptions[2].Checked ||
                (each && checkLoadBox.SelectedIndex >= 0 && checkUnloadBox.SelectedIndex >= 0);
            SetEnabled(checkConfirm, ctl.CanCheck && chosen);
        }

        void OnCheckConfirm()
        {
            string recovery = ctl.State.Recovery;
            if (!ctl.CanCheck || recovery.Length < 13) return;
            char load, unload;
            if (checkOptions[0].Checked) { load = '1'; unload = '0'; }
            else if (checkOptions[1].Checked) { load = '0'; unload = '1'; }
            else if (checkOptions[2].Checked) { load = '0'; unload = '0'; }
            else if (checkOptions[3].Checked && checkLoadBox.SelectedIndex >= 0 && checkUnloadBox.SelectedIndex >= 0)
            {
                load = checkLoadBox.SelectedIndex == 0 ? '1' : '0';
                unload = checkUnloadBox.SelectedIndex == 0 ? '1' : '0';
            }
            else return;
            ctl.ConfirmOccupancy(recovery, load, unload);
        }

        // ---------------- 작은 도우미 ----------------
        static void SetText(Control control, string text) { if (control.Text != text) control.Text = text; }
        static void SetEnabled(Control control, bool enabled) { if (control.Enabled != enabled) control.Enabled = enabled; }

        static void SetColors(Control control, Color back, Color fore)
        {
            if (control.BackColor != back) control.BackColor = back;
            if (control.ForeColor != fore) control.ForeColor = fore;
        }

        void SetVisible(Control control, bool visible)
        {
            bool current;
            if (shown.TryGetValue(control, out current) && current == visible) return;
            shown[control] = visible;
            control.Visible = visible;
        }

    }
}
