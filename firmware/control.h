#pragma once

// ================================================================================================
// Control
// ================================================================================================
// [설명] 수업 자료에 없는 부분의 설명 주석은 '// [설명]'으로 시작합니다.
//        공용 변수의 실제 정의와, 모터 출력·비상 정지·리프트 위치 관리·안전 검사를 담당하는 파일입니다.

Servo leftServo;
Servo rightServo;
Servo liftServo;
// [설명] 블루투스용 소프트웨어 시리얼 객체(RX=D2, TX=D3).
NeoSWSerial bt(PIN_BT_RX, PIN_BT_TX);
JobStore jobStore;
RunCalibration runCalibration;
CalibrationSetup calibrationSetup = CAL_NEED_LINE;
State state = INIT;
State previousState = INIT;
Route route = TO_LOAD;
Rear rear = UNKNOWN;

// Job and route progress.
uint8_t loadCell = 0;
uint8_t unloadCell = 0;
uint8_t segment = 0;
uint8_t junctions = 0;
bool jobActive = false;
bool returningByRequest = false;
bool startPending = false;
bool requiresCheck = false;
bool exitPending = false;
bool discardLegacyCalibration = false;
uint8_t calibrationReportIndex = 0;
bool operatorClearedFork = false;
char cargo = '0';
char emergencyReason = '-';
char exitKind = '-';
StopCause emergencyCause = STOP_UNSPECIFIED;
uint8_t emergencyId = 0;
bool manualRecovery = false;
bool lineNotice = false;
bool heardPermit = false;
bool stopRequested = false;
unsigned long lastPermit = 0;
unsigned long now = 0;
unsigned long elapsed = 0;
unsigned long stateMs = 0;
bool nearTiming = false;
unsigned long nearSince = 0;

// Drive and lift commands.
int wheelLeft = 0;
int wheelRight = 0;
// [설명] static(파일 안 전역): 이 파일에서만 보이는 변수. applied~ = 실제로 서보에 마지막으로 보낸 값.
//        새 명령(wheelLeft 등)과 다를 때만 서보에 다시 써서 불필요한 갱신을 줄입니다.
static int appliedLeft = 0;
static int appliedRight = 0;
long liftPos = 0;
long liftTarget = 0;
int8_t liftDrive = 0;
static int8_t appliedLift = 0;
unsigned long manualMs = 0;
unsigned long lastManual = 0;
bool manualHeld = false;

// Sensor readings.
int lineValue[3];
uint8_t trackMask = 0;
bool black[3];
bool frontDetected;
uint8_t frontHits = 0;
bool lineFresh = false;
bool lineValid = false;
bool irPending = false;
bool frontIrRequested = false;
char frontIrReport = '-';
unsigned long lineMs = 0;
unsigned long irSampleMs = 0;
uint8_t allBlackSamples = 0;
uint8_t freshLineSamples = 0;

// Odometry.
unsigned long odometer = 0;
unsigned long reverseOdometer = 0;
unsigned long stateOdometer = 0;
unsigned long sensorMotion = 0;

// Line tracking and route progress.
bool lineRecovering = false;
bool leavingStartStripe = false;
uint8_t startSeenMask = 0;
unsigned long motionTarget = 0;
bool shelfExtraDriving = false;
unsigned long shelfExtraDrivenMs = 0;
unsigned long advanceOdometer = 0;

// Turn and shelf approach.
int8_t turnDirection = 1;
bool turnForCorner = false;
bool turnForExit = false;
bool exitEdgeTracking = false;
bool homeSideEntered = false;
bool pickApproachExtra = false;
unsigned long approachMs = 0;
unsigned long pickApproachMs = 0;
unsigned long approachOdometer = 0;
bool resumeRecorded = false;
uint8_t selectedLoad = NO_CELL;
uint8_t selectedUnload = NO_CELL;

// [설명] 주행에 필요한 실측 설정값(속도, 제동, 접근 시간 등)이 모두 채워졌는지 확인합니다. 하나라도 0이면 자동 작업 금지.
bool calibrated() {
  return FORWARD_MM_PER_S && REVERSE_MM_PER_S && APPROACH_LIMIT_MS && BRAKING_VALUES_SET &&
         AXLE_TO_SENSOR_TENTHS_MM > LINE_HALF_TENTHS_MM;
}

// [설명] 바퀴가 실제로 움직이는 명령을 받고 있는지(정지가 아닌지).
bool wheelsDriven() {
  return appliedLeft != 0 || appliedRight != 0;
}

// [설명] 앱의 주행 허가 신호('V')를 최근 600ms 안에 받았는지. 받지 못했으면 움직이지 않습니다.
bool permitted() {
  return heardPermit && now - lastPermit < PERMIT_TIMEOUT_MS;
}

// [설명] 추측 항법(dead reckoning): 엔코더 없이 '명령한 속도 × 경과 시간'으로 이동량을 누적합니다.
//          전진·후진 거리를 따로 쌓고, 제자리 회전(좌우 속도 합 0)은 거리에 넣지 않습니다.
//          리프트도 '움직인 ms'를 더하고 빼서 현재 높이(liftPos)를 추정합니다.
void accountMotion() {
  if (state == ADVANCE && shelfExtraDriving && appliedLeft > 0 && appliedRight > 0)
    shelfExtraDrivenMs += elapsed;
  // Odometry counts the commanded speed sum; a pivot (sum zero) adds nothing.
  const int sum = appliedLeft + appliedRight;
  if (appliedLeft >= 0 && appliedRight >= 0 && sum > 0) odometer += elapsed * sum;
  if (appliedLeft <= 0 && appliedRight <= 0 && sum < 0) reverseOdometer += elapsed * -sum;
  const int motion = abs(appliedLeft) + abs(appliedRight);
  sensorMotion += elapsed * static_cast<unsigned long>(motion > SEAM_IDLE_SPEED ? motion : SEAM_IDLE_SPEED);
  if (state == APPROACH && sum > 0) {
    if (pickApproachExtra) pickApproachMs += elapsed;
    else approachMs += elapsed;
  }
  if (appliedLift != 0) {
    bool manual = state == INIT || state == EMERGENCY;
    if (manual) manualMs += elapsed;
    else liftPos = constrain(liftPos + appliedLift * static_cast<long>(elapsed), 0L, LIFT_FULL_STROKE_MS);
  }
}

// [설명] loop() 한 바퀴 동안 정한 바퀴·리프트 명령을 실제 서보 펄스로 내보냅니다.
//        허가가 없거나 정지 요청이 있으면 무조건 0(정지)으로 덮어씁니다. 좌우 보정 비율(PCT)도 여기서 적용.
void applyOutputs() {
  if (!permitted() || stopRequested) {
    wheelLeft = wheelRight = 0;
    liftDrive = 0;
  }
  if (appliedLeft != wheelLeft) {
    int trim = wheelLeft >= 0 ? LEFT_FORWARD_PCT : LEFT_REVERSE_PCT;
    leftServo.writeMicroseconds(LEFT_WHEEL_NEUTRAL_US + wheelLeft * trim / 100);
    appliedLeft = wheelLeft;
  }
  if (appliedRight != wheelRight) {
    int trim = wheelRight >= 0 ? RIGHT_FORWARD_PCT : RIGHT_REVERSE_PCT;
    rightServo.writeMicroseconds(RIGHT_WHEEL_NEUTRAL_US - wheelRight * trim / 100);
    appliedRight = wheelRight;
  }
  if (appliedLift != liftDrive) {
    liftServo.writeMicroseconds(liftDrive > 0 ? LIFT_UP_US : liftDrive < 0 ? LIFT_DOWN_US : SERVO_STOP_US);
    appliedLift = liftDrive;
  }
}

// [설명] 상태 전환: 새 상태와 진입 시각·주행계 값을 기록하고, 폰에 상태 변화를 보고하도록 표시합니다.
void enter(State next) {
  state = next;
  stateMs = now;
  stateOdometer = odometer;
  report(REPORT_STATUS);
  report(REPORT_READY);
  report(REPORT_EMERGENCY);
  report(REPORT_ZONE);
  lineRecovering = lineNotice = false;
  resetRouteCandidates();
  if (next != EMERGENCY) digitalWrite(PIN_RED_LED, LOW);
}

// [설명] 비상 정지: 모든 모터를 멈추고 EMERGENCY 상태로 들어갑니다.
//          reason 글자: C=조작자 정지, B=통신 끊김, R=후방 장애물, A=선반 접근 실패, T/N/L=주행·경로·라인 문제
//          manualRecovery: 회전/선반 작업 중처럼 그 자리에서 이어 갈 수 없는 경우 → 사람이 출발점으로 옮겨야 함
void engageEmergency(char reason, StopCause cause) {
  wheelLeft = wheelRight = 0;
  liftDrive = 0;
  manualHeld = false;
  if (state == EMERGENCY) {
    applyOutputs();
    return;
  }
  if (measuringCalibration()) cancelCalibrationMeasurement(F("CAL FAIL STOP"));
  previousState = state;
  emergencyReason = reason;
  emergencyCause = cause;
  switch (reason) {
    case 'C': emergencyCause = STOP_OPERATOR; break;
    case 'B': emergencyCause = STOP_LINK; break;
    case 'R': emergencyCause = STOP_REAR; break;
    case 'A': emergencyCause = STOP_APPROACH; break;
  }
  manualRecovery = state == INIT || state == CELL_PREP || state == ADVANCE || state == TURN_SETTLE || state == TURN ||
                   state == EXIT_ADVANCE || lineRecovering || state == PICK ||
                   state == DROP || reason == 'T' || reason == 'N' || reason == 'L';
  if (manualRecovery && !strchr("TNL", reason)) emergencyReason = 'T';
  ++emergencyId;
  resumeRecorded = false;
  enter(EMERGENCY);
  report(REPORT_STOP_CAUSE);
  applyOutputs();
}

// [설명] 리프트 목표 높이(맨 아래부터 올린 ms)를 0~최대 사이로 제한해 저장합니다.
void setLiftTarget(long value) {
  liftTarget = constrain(value, 0L, LIFT_FULL_STROKE_MS);
}

// [설명] 목표 높이까지 리프트를 올리거나 내립니다. 오차 20ms 이내면 도착(true).
//        방향을 바꿀 때는 한 번 멈췄다가(0) 반대로 돌려 서보에 무리가 가지 않게 합니다.
bool moveLift() {
  long remaining = liftTarget - liftPos;
  if (abs(remaining) <= LIFT_TOLERANCE_MS) {
    liftDrive = 0;
    return true;
  }
  int8_t next = remaining > 0 ? 1 : -1;
  liftDrive = appliedLift != 0 && appliedLift != next ? 0 : next;
  return false;
}

// [설명] 칸 번호 0~2는 위층, 3~5는 아래층(3x2 선반).
bool isUpper(uint8_t cell) {
  return cell < 3;
}

// Cargo is only raised or lowered while the robot stands still; an empty fork may move on the way.
bool liftCanFollow() {
  return LIFT_WHILE_DRIVING && (cargo == '0' || cargo == '2');
}

// [설명] 폰의 수동 '리프트 내리기' 버튼: 버튼 신호('L')가 계속 와야만 내리고, 300ms 끊기거나 최대 시간이 지나면 멈춥니다.
void moveManualLift() {
  if (!manualHeld || now - lastManual >= MANUAL_TIMEOUT_MS || manualMs >= MANUAL_LIMIT_MS) {
    manualHeld = false;
    liftDrive = 0;
  } else liftDrive = -1;
}

// [설명] 매 바퀴 안전 검사: 정지 요청 → 통신(허가) 끊김 → 후방 장애물 5초 지속 순서로 확인해 비상 정지합니다.
void checkSafety() {
  if (stopRequested) {
    engageEmergency('C');
    return;
  }
  if (state != INIT && state != WAIT && state != EMERGENCY && !permitted()) {
    engageEmergency('B');
    return;
  }
  if (state == INIT || state == WAIT || state == EMERGENCY) return;
  if (nearTiming && now - nearSince >= REAR_HOLD_MS) {
    engageEmergency('R');
  }
}
