#pragma once

// ================================================================================================
// Config
// ================================================================================================
// [설명] 수업 자료에 없는 부분의 설명 주석은 '// [설명]'으로 시작합니다.
//        이 파일은 핀 번호, 맵 치수, 속도, 시간 같은 설정값을 한곳에 모아 둔 곳입니다.
//        #pragma once: 이 헤더가 여러 번 #include 되어도 한 번만 읽히게 합니다.

// FRIBEE EDU / UNO. Calibration values at zero keep automatic jobs disabled.
// Bluetooth module RXD -> D3 and TXD -> D2.
// [설명] constexpr: 컴파일할 때 값이 정해지는 상수(#define보다 자료형이 분명함). uint8_t = 0~255 정수.
constexpr uint8_t PIN_BT_RX = 2, PIN_BT_TX = 3;
constexpr uint8_t PIN_IR_TX = 4, PIN_BUZZER = 5, PIN_US_TRIG = 6, PIN_US_ECHO = 7;
constexpr uint8_t PIN_FRONT_IR_RX = 9;
// [설명] 라인 센서 3개(왼쪽·가운데·오른쪽)를 아날로그 핀에 연결. 배열로 두어 반복문으로 읽습니다.
constexpr uint8_t PIN_LINE[] = {A2, A3, A4};
constexpr uint8_t PIN_SERVO_LEFT = 10, PIN_SERVO_RIGHT = 11, PIN_SERVO_LIFT = 12, PIN_RED_LED = 0;
// [설명] 센서 배열의 칸 번호.
constexpr uint8_t LEFT = 0, CENTER = 1, RIGHT = 2;
// [설명] 비트마스크: 검은 선을 본 센서를 비트로 표시(왼=1, 가운데=2, 오른=4). 세 센서 상태를 숫자 하나로 비교할 수 있습니다.
//        예) 왼쪽+가운데 검정 = TRACK_LEFT | TRACK_CENTER = 3.
constexpr uint8_t TRACK_LEFT = 1 << LEFT, TRACK_CENTER = 1 << CENTER, TRACK_RIGHT = 1 << RIGHT;
constexpr uint8_t TRACK_ALL = TRACK_LEFT | TRACK_CENTER | TRACK_RIGHT;

// ---- Course geometry (38 mm tape, centre tracking) -------------------------------------------
// Side sensors sit 2.25 cm either side of the centre sensor, 0.35 cm outside the tape edges when
// centred. Normal L C R = white black white; a left branch shows L black, the corner square R black,
// the start/park marker (a wide cross stripe) all three black.
// [설명] 거리 단위 TENTHS_MM = 0.1mm. 정수만으로 소수점 아래 정밀도를 얻으려는 방법입니다(350 = 35.0mm).
constexpr uint16_t AXLE_TO_SENSOR_TENTHS_MM = 350;   // measured 3.5 cm
constexpr uint16_t SIDE_SENSOR_TENTHS_MM = 225;      // L-R spacing 4.5 cm
constexpr uint16_t LINE_WIDTH_TENTHS_MM = 380;       // 38 mm tape
constexpr uint16_t LINE_HALF_TENTHS_MM = LINE_WIDTH_TENTHS_MM / 2;
// Sensors leave a crossing line at its far edge; the axle is then (axle-to-sensor - half width)
// short of the crossing centre. Corner, branch and shelf exit all use this advance.
constexpr uint16_t TURN_ADVANCE_TENTHS_MM = AXLE_TO_SENSOR_TENTHS_MM - LINE_HALF_TENTHS_MM;
// Extra forward travel before a corner or shelf-entry turn.
constexpr uint16_t TURN_EXTRA_TENTHS_MM = 100;
// Then straight on for this long (wheels really driving) before the turn.
constexpr unsigned long SHELF_ENTRY_EXTRA_FORWARD_MS = 100, CORNER_EXTRA_FORWARD_MS = 100;
// After a corner turn: CORNER_NUDGE_COUNT times forward CORNER_NUDGE_MS, stop, re-check w B B (user).
constexpr uint8_t CORNER_NUDGE_COUNT = 3;
constexpr unsigned long CORNER_NUDGE_MS = 100, CORNER_NUDGE_SETTLE_MS = 200;
// Shelf entry after B B w is found: stop TURN_SETTLE_MS, forward SHELF_NUDGE_MS, stop SHELF_NUDGE_SETTLE_MS,
// re-check B B w, SHELF_NUDGE_COUNT times.
constexpr uint8_t SHELF_NUDGE_COUNT = 1;
constexpr unsigned long SHELF_NUDGE_MS = 100, SHELF_NUDGE_SETTLE_MS = 200;
constexpr uint16_t BRANCH_MIN_TENTHS_MM = 200, BRANCH_MAX_TENTHS_MM = 800;  // L+C black length of a branch (3.8 cm nominal, wide for speed error)
// Map seams: a sensor change counts only after it held for this much travel (both wheels, so also while
// spinning). Standing still counts as SEAM_IDLE_SPEED, so a change settles in about 0.15 s.
// [설명] 맵 판 이음매(seam) 필터: 센서 값이 잠깐 바뀌는 것을 무시하고, 일정 거리 이상 유지돼야 진짜 변화로 인정.
constexpr uint16_t SEAM_FILTER_TENTHS_MM = 40;
constexpr int SEAM_IDLE_SPEED = 30;
// Tape lost: drive straight this far before arcing (bridges a seam gap).
constexpr uint16_t LINE_BRIDGE_TENTHS_MM = 100;
constexpr uint16_t CORNER_SYNC_TENTHS_MM = 100;      // centre and right turn white together at a line end
constexpr uint16_t MARKER_CONFIRM_TENTHS_MM = 100;   // all-black length that means the marker
constexpr uint16_t SIDE_STEER_LIMIT_TENTHS_MM = 100; // an N-side touch longer than this is a crossing: go straight
constexpr uint16_t POST_TURN_GUARD_TENTHS_MM = 150;  // ignore route events right after a turn
constexpr uint16_t LINE_RECOVERY_TENTHS_MM = 400, SHELF_RECOVERY_TENTHS_MM = 200;
constexpr unsigned long LINE_RECOVERY_LIMIT_MS = 2000, SHELF_RECOVERY_LIMIT_MS = 700;
constexpr uint16_t REVERSE_WINDOW_TENTHS_MM = 300;   // allowed error of the predicted reverse distance
// Past predicted + REVERSE_WINDOW the reverse goes on slowly for this long (wheels really driving)
// looking for the main line before the distance emergency.
constexpr unsigned long REVERSE_OVERRUN_MS = 2000;

// ---- Speeds (servo offset from neutral) --------------------------------------------------------
// [설명] 속도는 수업의 maneuver()처럼 '1500us에서 얼마나 더하고 뺄지'(오프셋)로 표현합니다.
constexpr int LINE_BASE_SPEED = 60, TURN_SPEED = 60, ALIGN_SPEED = 25;
// Slow in-place spin of a pivot looking for the line: start alignment, corner and shelf searches, the end
// of the exit turn (25 was too weak).
constexpr int PIVOT_SLOW_SPEED = 35;
// Shelf reverse: slow all the way, steered to keep B B w on the shelf line.
// The sensors sit 3.5 cm ahead of the axle, so reversing they trail. Turning the front toward the tape (as
// going forward) swings the leading axle away and the error grows (jack-knife, about x2.7 per second at
// speed 25). Instead the body is held at a small angle toward the side the sensors drifted to: the axle
// then backs toward the tape and pulls the sensors over. On B B w it straightens again.
// The angle is counted from the commanded steering: REVERSE_STEER on each wheel turns about 10 deg/s
// (measured 90 deg spins: wheel base about 13 cm with scrub), so one step of REVERSE_HEADING_STEP_MS is
// about 5 deg. Steps: w B w 1, w B B / w w B 2, B w w -2 (at most 10 deg, under offset / 3.5 cm).
constexpr int REVERSE_SPEED = 25, REVERSE_STEER = 8;
constexpr unsigned long REVERSE_HEADING_STEP_MS = 500, REVERSE_HEADING_TOL_MS = 50;
// Rear sensor while reversing: stop only after this many bad samples in a row (REAR_CHECK_MS apart).
constexpr uint8_t REAR_STOP_SAMPLES = 2;
constexpr int TRACK_CRAWL_SPEED = 25, TRACK_STEER = 12, TRACK_RECOVER_STEER = 18;
constexpr int START_MARKER_SPEED = 40;
// Pivots are decided by the sensors (see pivot.h). The guard only stops a spin that never finds a line.
constexpr uint8_t PIVOT_CONFIRM_SAMPLES = 6, PIVOT_MAX_REVERSALS = 3;
constexpr unsigned long PIVOT_GUARD_MS = 10000;

// [설명] 출발선 보정(라인 센서 값 측정)이 이 시간 안에 끝나지 않으면 실패로 처리합니다.
constexpr unsigned long CAL_MEASURE_TIMEOUT_MS = 250;
constexpr int SERVO_STOP_US = 1500, LIFT_UP_US = 1300, LIFT_DOWN_US = 1700;
// Boe-Bot wheel servo reference: Parallax 900-00008. Center each wheel at its measured neutral if needed.
constexpr int LEFT_WHEEL_NEUTRAL_US = SERVO_STOP_US, RIGHT_WHEEL_NEUTRAL_US = SERVO_STOP_US;
// [설명] 좌우 바퀴 서보의 실제 속도 차이를 맞추는 보정 비율(%). 같은 명령에서 똑바로 가도록 한쪽 출력을 줄입니다.
constexpr int LEFT_FORWARD_PCT = 82, RIGHT_FORWARD_PCT = 100;
constexpr int LEFT_REVERSE_PCT = 100, RIGHT_REVERSE_PCT = 88;  // test/reverse_4s
constexpr unsigned int IR_FREQ_HZ = 38000;
constexpr unsigned long IR_PERIOD_MS = 25, IR_BURST_MS = 8;
// [설명] 리프트는 위치 센서가 없어서 '맨 아래에서 몇 ms 동안 올렸는지'로 높이를 추정합니다(시간 = 위치).
constexpr long LIFT_FULL_STROKE_MS = 11000, LIFT_TOLERANCE_MS = 20;  // limit of lift travel time
// Shelf heights in ms of lift travel from the bottom (not yet measured on the real shelves).
constexpr long LOWER_PICK_APPROACH_MS = 2000, LOWER_UNLOAD_APPROACH_MS = 3700;
constexpr long LOWER_SHELF_DROP_MS = 1600;
constexpr long LOWER_SHELF_PICK_MS = 3700;
constexpr long UPPER_SHELF_TOP_MS = LIFT_FULL_STROKE_MS;       // finish pickup at full height
constexpr long UPPER_PICK_APPROACH_MS = 9000;
constexpr long UPPER_SHELF_APPROACH_MS = LIFT_FULL_STROKE_MS;  // enter for unloading at full height
constexpr long UPPER_SHELF_DROP_MS = 9000;
// Carrying cargo from the load shelf to the unload shelf the fork travels at this height instead of the
// bottom. An app return ('X'), an empty fork and parking still use the bottom.
constexpr long CARGO_TRAVEL_MS = 5000;
constexpr unsigned long REAR_NEAR_CM = 10, REAR_CHECK_MS = 100, REAR_HOLD_MS = 5000;
// [설명] 라인 센서는 1.5ms마다 읽고, 최근 3번 값의 평균(이동 평균)을 사용해 잡음을 줄입니다.
constexpr unsigned long LINE_SAMPLE_US = 1500;
constexpr unsigned long LINE_MAX_AGE_MS = 8, LINE_STALE_LIMIT_MS = 300;
constexpr uint8_t LINE_AVERAGE_COUNT = 3;
constexpr uint8_t LINE_CONFIRM_SAMPLES = 2;
// Start: leave the marker (3x the former 1.2 s limit), run on 1 s, then pivot-scan for the tape.
constexpr unsigned long START_STRIPE_EXIT_MS = 3600, START_RUN_OUT_MS = 1000;
constexpr uint8_t START_MARKER_CLEAR_SAMPLES = 4;
constexpr unsigned long TURN_SETTLE_MS = 150;
// Timed 90 deg turns at TURN_SPEED, measured with test/turn_right_90 (corner) and test/turn_left_90
// (shelf entry). PCT = wheel output share used in those tests.
constexpr unsigned long TURN_RIGHT_90_MS = 1220, TURN_LEFT_90_MS = 1200, TIMED_TURN_SETTLE_MS = 300;
constexpr unsigned long SHELF_SCAN_STEP_MS = 450, SHELF_SCAN_MAX_LEG_MS = 2700;
// Shelf-entry left spin stops on B B w; this only limits it (twice the measured 90 deg time).
constexpr unsigned long SHELF_TURN_LIMIT_MS = 2 * TURN_LEFT_90_MS;
constexpr int TURN_RIGHT_LEFT_PCT = 82, TURN_RIGHT_RIGHT_PCT = 82;   // right turn: left forward, right reverse
constexpr int TURN_LEFT_LEFT_PCT = 100, TURN_LEFT_RIGHT_PCT = 100;   // left turn: left reverse, right forward
// An empty fork follows its height target while the wheels move. Set false to lift only while stopped.
constexpr bool LIFT_WHILE_DRIVING = false;  // user: wheels stop while the lift moves
// [설명] MANUAL_TIMEOUT_MS: 폰의 수동 리프트 버튼 신호가 끊겼다고 볼 시간(ms).
constexpr unsigned long MAX_ECHO_US = 3000, ECHO_START_US = 2000, MANUAL_TIMEOUT_MS = 300;
constexpr unsigned long MANUAL_LIMIT_MS = LIFT_FULL_STROKE_MS;

// Measured (test/forward_4s, test/reverse_4s): 34 cm in 4 s at speed 60 both ways.
// [설명] 바퀴 엔코더가 없으므로 '속도 60에서 초당 85mm'라는 실측값으로 이동 거리를 계산합니다(추측 항법).
constexpr uint16_t FORWARD_MM_PER_S = 85, REVERSE_MM_PER_S = 85; // at speed LINE_BASE_SPEED
constexpr uint16_t FORWARD_BRAKE_MS = 20, REVERSE_BRAKE_MS = 20;
constexpr uint16_t APPROACH_LIMIT_MS = 5000, PICK_APPROACH_EXTRA_MS = 500;
// Shelf approach: ignore the front IR for the first part of the shelf line.
constexpr uint16_t APPROACH_IR_IGNORE_TENTHS_MM = 300;
// Front IR must detect this many times in a row (25 ms apart) before the shelf counts.
constexpr uint8_t FRONT_IR_CONFIRM = 4;
constexpr bool BRAKING_VALUES_SET = true; // Provisional values are enabled for this test.
