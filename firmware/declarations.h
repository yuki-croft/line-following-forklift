#pragma once

// ================================================================================================
// Declarations
// ================================================================================================
// [설명] 경로 사건: 없음 / 왼쪽 분기선 / 오른쪽 모서리(선 끝) / 출발·주차 표시줄.
enum RouteEvent : uint8_t { EVENT_NONE, EVENT_BRANCH, EVENT_CORNER, EVENT_MARKER };
// [설명] 출발 단계: 표시줄 벗어나기 → 1초 라인 주행 → 정지 → 제자리 회전으로 선에 정렬.
enum StartPhase : uint8_t { START_LEAVE_MARKER, START_RUN_OUT, START_SETTLE, START_SCAN };
// [설명] 회전 엔진 단계: 떠나기 / 찾기 / 정렬 / (선반용) 목표 패턴 찾기 / 패턴 폭 재기 / 가운데로 되돌기 / 정지 후 확인.
enum PivotPhase : uint8_t { PV_LEAVE, PV_SEEK, PV_ALIGN, PV_FIND_WINDOW, PV_WINDOW, PV_RETURN, PV_VERIFY };
// [설명] 시간 기반 90도 회전 단계: 실측 시간만큼 회전 → 정지 → (필요 시) 느린 탐색 → 조금 전진(nudge) → 정지 후 재확인.
enum TimedPhase : uint8_t { TIMED_SPIN, TIMED_SETTLE, TIMED_SEARCH, TIMED_PRE_NUDGE, TIMED_NUDGE, TIMED_NUDGE_SETTLE };

// ================================================================================================
// ===== declarations.h (공용 상태·변수·함수 선언)
// ================================================================================================
// [설명] 수업 자료에 없는 부분의 설명 주석은 '// [설명]'으로 시작합니다.
//        각 모듈이 함께 쓰는 상태 이름, 변수, 함수 선언을 모아 둔 공용 헤더입니다.

// [설명] 전방 선언: 클래스 이름만 미리 알려 두고, 정의가 필요한 곳보다 먼저 클래스 이름을 알립니다.
class Servo;
class NeoSWSerial;
class JobStore;
struct RunCalibration;

// [설명] 상태 머신(State machine)의 상태 목록. 지게차는 항상 이 중 하나의 상태에 있고, 상태마다 할 일이 다릅니다.
//          INIT 초기화 대기 / WAIT 출발 대기 / TRACK 라인 따라 주행 / CELL_PREP 선반 앞 포크 높이 맞추기
//          ADVANCE 교차점까지 조금 더 전진 / TURN_SETTLE 회전 전 정지 / TURN 회전 / APPROACH 선반 접근
//          PICK 짐 들기 / DROP 짐 내리기 / REVERSE 후진으로 빠져나오기 / EXIT_ADVANCE 본선까지 전진
//          TRAVEL_HEIGHT 이동용 포크 높이 맞추기 / PARK 출발점 주차 / EMERGENCY 비상 정지
enum State : uint8_t {
  INIT, WAIT, TRACK, CELL_PREP, ADVANCE, TURN_SETTLE, TURN,
  APPROACH, PICK, DROP, REVERSE, EXIT_ADVANCE, TRAVEL_HEIGHT, PARK, EMERGENCY
};
// [설명] 경로: 상차 칸으로 / 하차 칸으로 / 출발점으로 복귀.
enum Route : uint8_t { TO_LOAD, TO_UNLOAD, RETURN };
enum Rear : uint8_t { UNKNOWN, CLEAR, NEAR };
// [설명] 출발선 보정 단계: 출발선에 놓아야 함 / 측정 중 / 준비 완료.
enum CalibrationSetup : uint8_t { CAL_NEED_LINE, CAL_READ_LINE, CAL_READY };
// [설명] 비상 정지 원인 코드. 앱에 16진수로 보내 무엇 때문에 멈췄는지 보여 줍니다.
//          0x0_: 일반(조작자·통신·후방·접근), 0x1_: 라인 인식, 0x2_: 경로 판단, 0x3_: 회전·정렬·후진.
enum StopCause : uint8_t {
  STOP_UNSPECIFIED = 0, STOP_OPERATOR = 1, STOP_LINK = 2, STOP_REAR = 3, STOP_APPROACH = 4,
  STOP_LINE_STALE = 0x10, STOP_LINE_UNSEEN = 0x11, STOP_LINE_SIDE_LOST = 0x12, STOP_CENTER_TIMEOUT = 0x13,
  STOP_START_MARKER = 0x14, STOP_START_LINE = 0x15,
  STOP_UNEXPECTED_CORNER = 0x20, STOP_BRANCH_COUNT = 0x21, STOP_MARKER_ORDER = 0x22, STOP_PARK_LINE = 0x23,
  STOP_CROSSING = 0x30, STOP_ADVANCE_DISTANCE = 0x31, STOP_TURN_LINE = 0x32,
  STOP_ALIGN_TIMEOUT = 0x33, STOP_ALIGN_DISTANCE = 0x34, STOP_ALIGN_IR = 0x35,
  STOP_REVERSE_DISTANCE = 0x36, STOP_REAR_SIGNAL = 0x37, STOP_REVERSE_MARKER = 0x38
};
// [설명] 폰으로 보낼 보고 종류. 각 항목이 32비트 변수의 비트 하나에 대응하며, 보낼 것은 비트를 켜 두고 하나씩 전송합니다.
enum PhoneReport : uint8_t {
  REPORT_ACK, REPORT_EMERGENCY, REPORT_STOP_PENDING, REPORT_STOP_CAUSE, REPORT_LINK,
  REPORT_START_CHECK, REPORT_START_CHECK_RIGHT, REPORT_START_SEEN, REPORT_START_RESULT,
  REPORT_NOTICE, REPORT_CAL_SETUP, REPORT_LINK_DETAIL, REPORT_RECOVERY,
  REPORT_OCCUPANCY, REPORT_JOB, REPORT_SELECTION, REPORT_READY,
  REPORT_POSITION, REPORT_ZONE, REPORT_STATUS, REPORT_CALIBRATION, REPORT_LINE, REPORT_FRONT_IR, REPORT_COUNT
};

// State shared across the sketch's control modules.
// [설명] extern: '이 변수는 다른 파일(control.h)에 실제로 있다'는 선언. 여러 파일이 같은 변수를 공유합니다.
extern Servo leftServo;
extern Servo rightServo;
extern Servo liftServo;
extern NeoSWSerial bt;
extern JobStore jobStore;
extern RunCalibration runCalibration;
extern CalibrationSetup calibrationSetup;
extern State state;
extern State previousState;
extern Route route;
extern Rear rear;

// Job and route progress.
extern uint8_t loadCell;
extern uint8_t unloadCell;
extern uint8_t segment;
extern uint8_t junctions;
extern bool jobActive;
extern bool returningByRequest;
extern bool startPending;
extern bool requiresCheck;
extern bool exitPending;
extern bool discardLegacyCalibration;
extern uint8_t calibrationReportIndex;
extern bool operatorClearedFork;
extern char cargo;
extern char emergencyReason;
extern char exitKind;
extern StopCause emergencyCause;
extern uint8_t emergencyId;
extern bool manualRecovery;
extern bool lineNotice;
extern bool heardPermit;
extern bool stopRequested;
extern unsigned long lastPermit;
extern unsigned long now;
extern unsigned long elapsed;
extern unsigned long stateMs;
extern bool nearTiming;
extern unsigned long nearSince;

// Drive and lift commands.
extern int wheelLeft;
extern int wheelRight;
extern long liftPos;
extern long liftTarget;
extern int8_t liftDrive;
extern unsigned long manualMs;
extern unsigned long lastManual;
extern bool manualHeld;

// Sensor readings.
extern int lineValue[3];
extern uint8_t trackMask;
extern bool black[3];
extern bool frontDetected;
extern uint8_t frontHits;  // consecutive front IR detections while at the shelf
extern bool lineFresh;
extern bool lineValid;
extern bool irPending;
extern bool frontIrRequested;
extern char frontIrReport;
extern unsigned long lineMs;
extern unsigned long irSampleMs;
extern uint8_t allBlackSamples;
extern uint8_t freshLineSamples;

// Odometry: commanded wheel speed x ms, forward and reverse. Convert with travelTenths().
// [설명] 주행계(odometer): '바퀴 속도 합 × ms'를 누적한 값. travelTenths()로 0.1mm 단위 거리로 바꿉니다.
extern unsigned long odometer;
extern unsigned long reverseOdometer;
extern unsigned long stateOdometer;
extern unsigned long sensorMotion;  // |left| + |right| x ms, at least SEAM_IDLE_SPEED; for the seam filter

// Line tracking and route progress.
extern bool lineRecovering;
extern bool leavingStartStripe;
extern uint8_t startSeenMask;
extern unsigned long motionTarget;
extern bool shelfExtraDriving;
extern unsigned long shelfExtraDrivenMs;
extern unsigned long advanceOdometer;  // odometer at the start of ADVANCE (kept across an emergency resume)

// Turn and shelf approach.
extern int8_t turnDirection;
extern bool turnForCorner;
extern bool turnForExit;
extern bool exitEdgeTracking;  // after a shelf exit until the next corner: L and C on the tape (B B w)
// Set by the corner into segment 0 (3 -> 0). Only then is the next all-black stripe the park marker:
// tracking B B w, the 0 -> 1 corner square also reads all black.
extern bool homeSideEntered;
bool bbwTracking();  // follow B B w: sides without branches (segments 0, 2) and after a shelf exit
extern bool pickApproachExtra;
extern unsigned long approachMs;
extern unsigned long pickApproachMs;
extern unsigned long approachOdometer;
extern bool resumeRecorded;
extern uint8_t selectedLoad;
extern uint8_t selectedUnload;

// ForkliftControl
bool calibrated();
bool permitted();
bool timedSpinActive();  // measured-time 90-degree spin running (lift held still)
bool wheelsDriven();  // wheel outputs written last loop were non-zero
void accountMotion();
void applyOutputs();
void enter(State next);
void engageEmergency(char reason, StopCause cause = STOP_UNSPECIFIED);
void setLiftTarget(long value);
bool moveLift();
bool isUpper(uint8_t cell);
bool liftCanFollow();
void moveManualLift();
void checkSafety();

// Sensors
bool lineDataFresh();
void resetLineAverage();
void sampleLines();
void sampleFrontIr();
void sampleRear();
bool rearClear();
bool rearBlocked();  // reversing: rear not clear for REAR_STOP_SAMPLES samples in a row
bool frontIrCurrent();

// LineTracking
unsigned long travelTenths(unsigned long raw);
unsigned long reverseTenths(unsigned long raw);
void driveAlongLine(int speed, int steer);
void stopLineRecovery(const __FlashStringHelper *reason, StopCause cause);
bool lineStale();
void resetLineFollow();
void followLine(bool shelf, int cruise = LINE_BASE_SPEED);

// RouteTracking
void resetRouteCandidates();
void beginStartDeparture();
void tickTrack();

// Maneuvers: one pivot engine for corners, shelf entry, shelf exit and the start scan.
// [설명] 제자리 회전(pivot) 진행 결과: 진행 중 / 성공 / 실패.
enum PivotResult : uint8_t { PIVOT_RUNNING, PIVOT_DONE, PIVOT_FAILED };
void pivotBegin(int8_t direction, bool leaveFirst, bool slow, bool center);
void pivotSetTarget(uint8_t mask);  // ALIGN stop pattern after pivotBegin (default w B w)
PivotResult pivotTick();
void startTurn();
void tickTurn();
void tickApproach();
void startReverse();
void tickReverse();

// JobControl
bool startSamplingReady();
bool needsInitialization();
// [설명] __FlashStringHelper*: F("...")로 만든, RAM이 아닌 플래시 메모리에 저장된 문자열을 가리키는 포인터.
//        UNO는 RAM이 2KB뿐이라 고정 문구는 플래시에 두어 RAM을 아낍니다.
const __FlashStringHelper *startBlock();
bool jobNeedsCargoCheck();
void clearStoredJob(bool retainSelection = false);
void requestStart();
void tickJobStore();
void prepareAtStart();
void tickState();
char statusCode();
bool allowRecovery(char kind);
void recover(char kind);

// PhoneControl
bool phoneFresh();
void report(PhoneReport kind);
void reportNotice(const __FlashStringHelper *text);
void reportStartResult(const __FlashStringHelper *text);
void reportAllPhone();
void pollCommands();
void servicePhone();
void tickOutput();

// CalibrationControl
bool measuringCalibration();
void setCalibrationSetup(CalibrationSetup next);
void cancelCalibrationMeasurement(const __FlashStringHelper *reason);
void beginCalibrationMeasurement();
void tickCalibrationSetup();
