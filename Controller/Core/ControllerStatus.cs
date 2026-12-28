using System;
using System.Globalization;

namespace ForkliftPc
{
    sealed partial class Controller
    {
        // ---------------- 화면 글 ----------------
        public string ConnectionText
        {
            get
            {
                if (Connected && State.LinkOk) return "연결됨";
                if (Connecting) return "연결 중";
                return Connected ? "통신 확인 중" : "연결 안 됨";
            }
        }

        public string OperatorStatus
        {
            get
            {
                if (!Connected) return Connecting ? "지게차에 연결 중" : "지게차를 연결하세요";
                if (!State.LinkOk) return "지게차 응답 확인 중";
                if (RetryStop) return "정지 확인 필요";
                if (stopId.Length > 0) return "정지 응답 대기 중";
                if (State.Emergency || stopConfirmed) return "비상 정지 상태";
                if (State.Recovery.Length > 0) return "작업 기록 확인 필요";
                if (State.IsReady) return "작업 준비 완료";
                if (State.LineLost) return "주행선을 찾는 중";
                string motion = State.MotionState;
                if (!State.JobActive)
                {
                    if (motion == "DONE") return "작업 완료";
                    if (motion == "RETURNED") return "복귀 완료";
                    return State.NeedsInit ? "출발 위치 준비" : "출발 조건 확인 중";
                }
                switch (motion)
                {
                    case "TO LOAD": return "상차장으로 이동 중";
                    case "APPROACH": return "상차 선반에 접근 중";
                    case "LIFT UP": return "화물을 들어 올리는 중";
                    case "REVERSE": return "선반에서 나오는 중";
                    case "TO UNLOAD": return "하차장으로 이동 중";
                    case "UNLOAD": return "하차 선반 작업 중";
                    case "RETURN": return "출발선으로 복귀 중";
                    default: return "작업 진행 중";
                }
            }
        }

        public string JobLine
        {
            get
            {
                if (State.JobActive) return "상차 " + State.JobText[0] + " → 하차 " + State.JobText[2];
                if (ReadyUi)
                {
                    return WorkSelected ? "상차 " + State.SelectedLoad + " → 하차 " + State.SelectedUnload
                        : "화물이 있는 상차 칸과 빈 하차 칸을 선택하세요.";
                }
                return "";
            }
        }

        public BannerKind BannerKind
        {
            get
            {
                if (stopFailed || stopId.Length > 0 || boardStopPending || State.Emergency) return BannerKind.Emergency;
                if (Connected && !State.LinkOk) return BannerKind.Warning;
                if (stopConfirmed) return BannerKind.Emergency;
                if (State.Recovery.Length > 0 || State.LineLost) return BannerKind.Warning;
                return BannerKind.None;
            }
        }

        public string BannerText
        {
            get
            {
                if (stopFailed) return "비상 정지 응답을 받지 못했습니다. [정지 재시도]를 누르세요.";
                if (stopId.Length > 0) return "비상 정지를 요청했습니다. 지게차 응답 대기 중입니다.";
                if (boardStopPending) return "지게차가 정지 명령의 일부만 받았습니다. [정지 재시도]를 눌러 정지를 확인하세요.";
                if (State.Emergency)
                {
                    string text = EmergencyMessage();
                    if ("TNL".IndexOf(State.EmergencyReason) >= 0) text += "\n지게차를 시작 위치에 놓고 포크와 방향을 확인하세요.";
                    if (Connected && !State.LinkOk) text += "\n" + LinkMessage();
                    if (stopConfirmed) text += "\n지게차의 정지 출력 확인";
                    return text;
                }
                if (Connected && !State.LinkOk) return LinkMessage();
                if (stopConfirmed) return "지게차의 정지 출력 확인";
                if (State.Recovery.Length > 0) return "작업 기록을 확인할 때까지 새 작업을 시작할 수 없습니다.";
                if (State.LineLost) return "지게차가 주행선을 다시 찾고 있습니다.";
                return "";
            }
        }

        string LinkMessage()
        {
            if (centerSilent) return "지게차 응답이 없습니다.";
            switch (State.LinkDetail)
            {
                case "LINK PHONE LOST": return "지게차가 이 컴퓨터의 연결 신호를 받지 못했습니다.";
                case "LINK FORKLIFT LOST": return "센터 연결됨 · 지게차 응답 없음";
                case "LINK BOTH LOST": return "연결 신호와 지게차 응답이 모두 끊겼습니다.";
                default: return lastLinkLine.Length == 0 ? "지게차의 첫 응답을 기다리고 있습니다." : "장비 응답이 끊겼습니다.";
            }
        }

        public string EmergencyMessage()
        {
            switch (State.StopCause)
            {
                case 0x01: return "비상 정지 버튼을 눌렀습니다.";
                case 0x02: return "통신 중단으로 정지했습니다.";
                case 0x03: return "후방 장애물로 정지했습니다.";
                case 0x04: return "가지선 접근 시간이 초과됐습니다.";
                case 0x10: return "라인 센서에서 새 측정값을 받지 못했습니다.";
                case 0x11: return "재탐색 범위에서 주행선을 찾지 못했습니다.";
                case 0x12: return "옆 센서가 선을 잡았다가 다시 놓쳤습니다.";
                case 0x13: return "중앙 센서가 주행선을 안정적으로 잡지 못했습니다.";
                case 0x14: return "출발 표식을 제한 시간 안에 벗어나지 못했습니다.";
                case 0x15: return "출발 표식을 벗어난 뒤 중앙 주행선을 잡지 못했습니다.";
                case 0x20: return "예정 위치와 다른 곳에서 모서리가 감지됐습니다.";
                case 0x21: return "예정된 개수보다 많은 선반 분기가 감지됐습니다.";
                case 0x22: return "복귀 경로에서 출발 표식이 예상보다 일찍 감지됐습니다.";
                case 0x23: return "주차 중 출발 표식의 감지가 풀렸습니다.";
                case 0x30: return "회전할 가로선의 통과 구간을 확인하지 못했습니다.";
                case 0x31: return "회전 전 위치 맞춤 거리를 계산할 수 없습니다.";
                case 0x32: return "회전 중 새 주행선을 찾지 못했습니다.";
                case 0x33: return "회전 뒤 중앙 맞춤 시간이 초과됐습니다.";
                case 0x34: return "회전 뒤 중앙 맞춤 거리가 초과됐습니다.";
                case 0x35: return "회전 뒤 정렬 중 전방 적외선 센서가 물체를 감지했습니다.";
                case 0x36: return "후진 중 예상 거리 내에서 이탈 표식을 찾지 못했습니다.";
                case 0x37: return "후진 중 후방 초음파 센서 응답이 끊겼습니다.";
                case 0x38: return "후진 중 이탈 표식이 예상보다 일찍 감지됐습니다.";
            }
            switch (State.EmergencyReason)
            {
                case 'R': return "후방 장애물로 정지했습니다.";
                case 'S': return "측면 장애물로 정지했습니다.";
                case 'A': return "가지선 접근 시간이 초과됐습니다.";
                case 'L': return "재탐색 범위에서 주행선을 찾지 못했습니다.";
                case 'N': return "감지한 선의 위치가 예정 경로와 맞지 않습니다.";
                case 'B': return "통신 중단으로 정지했습니다.";
                case 'C': return "비상 정지 버튼을 눌렀습니다.";
                default: return "비상 정지 상태";
            }
        }

        public string StopButtonText { get { return RetryStop ? "정지 재시도" : "비상 정지"; } }
    }
}
