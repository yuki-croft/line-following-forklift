#pragma once

// ---- Shelf approach and exit ----------------------------------------------------------------
// [설명] 선반 접근 거리, 후진 시작 위치, 후방이 마지막으로 비어 있던 시각, 예상 거리를 넘겨 후진한 시간.
static unsigned long approachTenths = 0, reverseStart = 0, reverseLastClear = 0, reverseOverrunMs = 0;
static bool reverseOverrunDriving = false;
// Reverse steering (see REVERSE_STEER in config.h). Heading in ms of steering since the reverse
// began, + = front turned left (counter-clockwise).
static long reverseHeading = 0;
static int8_t reverseStep = 0, reverseSteer = 0;

// [설명] 선반 접근: 선반 진입선을 따라가다가 전방 적외선이 4번 연속 감지되면 선반 도착.
//          처음 3cm는 적외선을 무시(선반 틀이나 포크를 잘못 감지하는 것 방지).
//          상차라면 조금 더 들어간 뒤, 들기/내리기 높이를 정하고 기록을 저장한 뒤 PICK/DROP으로.
void tickApproach() {
  if (!pickApproachExtra) {
    if (approachMs >= APPROACH_LIMIT_MS) {
      engageEmergency('A');
      return;
    }
    // Drive this far onto the shelf line before trusting the front IR: right after the turn it can
    // see the shelf frame or the raised fork and stop before the robot has entered at all.
    if (travelTenths(odometer - approachOdometer) < APPROACH_IR_IGNORE_TENTHS_MM) {
      followLine(true);
      return;
    }
    if (!frontIrCurrent() || irSampleMs - stateMs > 0x7FFFFFFFUL) return;
    // The shelf counts only after FRONT_IR_CONFIRM detections in a row (motor noise can flip one).
    if (frontHits < FRONT_IR_CONFIRM) {
      followLine(true);
      return;
    }
    lineRecovering = false;
    pickApproachExtra = route == TO_LOAD;
  }
  if (pickApproachExtra && pickApproachMs < PICK_APPROACH_EXTRA_MS) {
    wheelLeft = wheelRight = ALIGN_SPEED;
    return;
  }
  setLiftTarget(route == TO_LOAD ? (isUpper(loadCell) ? UPPER_SHELF_TOP_MS : LOWER_SHELF_PICK_MS)
                                : (isUpper(unloadCell) ? UPPER_SHELF_DROP_MS : LOWER_SHELF_DROP_MS));
  cargo = '?';
  jobStore.record.phase = route == TO_LOAD ? JOB_PICKING : JOB_DROPPING;
  jobStore.save();
  enter(route == TO_LOAD ? PICK : DROP);
}

// [설명] 후진 시작: 들어간 거리를 기억해 두고(나올 거리 예측), 방향 기록을 0으로 초기화.
void startReverse() {
  approachTenths = travelTenths(odometer - approachOdometer);
  reverseStart = reverseOdometer;
  reverseLastClear = now;
  reverseOverrunMs = 0;
  reverseOverrunDriving = false;
  reverseHeading = 0;  // the approach followed the shelf line: start straight
  reverseStep = reverseSteer = 0;
  enter(REVERSE);
}

// Target heading step from the shelf-line pattern (target B B w: sensors right of the tape centre).
// Sensors left of the target -> front to the left, so the backing axle moves right; right -> front right.
// [설명] 후진 중 센서 패턴으로 차체를 얼마나 기울일지(단계) 정합니다. 목표 패턴 B B w면 0(똑바로).
static void updateReverseStep() {
  if (!lineDataFresh()) return;
  switch (trackMask) {
    case TRACK_LEFT | TRACK_CENTER: reverseStep = 0; break;    // B B w: on target, straighten
    case TRACK_CENTER: reverseStep = 1; break;                 // w B w: about 1 cm left
    case TRACK_CENTER | TRACK_RIGHT:                           // w B B: about 2 cm left
    case TRACK_RIGHT: reverseStep = 2; break;                  // w w B: further left
    case TRACK_LEFT: reverseStep = -2; break;                  // B w w: about 2 cm right
    default: break;                                            // all white or other: keep
  }
}

// [설명] 후진 한 단계: 예상 거리를 크게 넘기면 비상 정지, 후방이 막혀 있으면 대기(5초 넘게 센서 이상이면 비상 정지).
//          본선 가로줄(세 센서 검정)에 닿으면 본선 중심까지 앞으로 갈 거리를 계산하고 이동 높이 맞추기로.
//          그 전에는 센서가 바퀴 앞에 있어 후진 조향이 반대로 작용하므로, 각도를 조금씩만 유지하며 천천히 후진합니다.
void tickReverse() {
  if (reverseOverrunDriving) {
    // Count only time the wheels really reversed past the far limit.
    if (wheelsDriven()) reverseOverrunMs += elapsed;
    reverseOverrunDriving = false;
  }
  // Count the steering the wheels really did since the last tick.
  if (reverseSteer && wheelsDriven()) reverseHeading += reverseSteer > 0 ? static_cast<long>(elapsed) : -static_cast<long>(elapsed);
  reverseSteer = 0;
  // Reversing out of the branch, both side sensors reach the main line together (all black).
  // The axle is then TURN_ADVANCE past the main line centre, as after a crossing going forward.
  const unsigned long travelled = reverseTenths(reverseOdometer - reverseStart);
  const unsigned long predicted = approachTenths + TURN_ADVANCE_TENTHS_MM;
  // Every reverse is slow (REVERSE_SPEED) and steered. Backing out after a problem at the shelf (app 'X'):
  // the approach distance may be wrong (wheels stalled or the line was lost), so the main line counts
  // whenever it comes. The far limit stays.
  const bool recovery = returningByRequest;
  // Past the far limit: keep reversing slowly for REVERSE_OVERRUN_MS, then stop.
  const bool overrun = travelled > predicted + REVERSE_WINDOW_TENTHS_MM;
  if (overrun && reverseOverrunMs >= REVERSE_OVERRUN_MS) {
    engageEmergency('T', STOP_REVERSE_DISTANCE);
    return;
  }
  if (rearBlocked()) {
    if (rear == UNKNOWN && now - reverseLastClear >= REAR_HOLD_MS) engageEmergency('T', STOP_REAR_SIGNAL);
    return;
  }
  reverseLastClear = now;
  if (lineDataFresh() && allBlackSamples >= LINE_CONFIRM_SAMPLES) {
    if (!recovery && travelled + REVERSE_WINDOW_TENTHS_MM < predicted) {
      engageEmergency('T', STOP_REVERSE_MARKER);
      return;
    }
    // Forward distance back to the centre, plus the slow reverse coast, minus the forward coast.
    const unsigned long reverseCoast = static_cast<unsigned long>(REVERSE_MM_PER_S) * REVERSE_SPEED / LINE_BASE_SPEED *
                                       REVERSE_BRAKE_MS / 100;
    const unsigned long forwardCoast = static_cast<unsigned long>(FORWARD_MM_PER_S) * FORWARD_BRAKE_MS / 100;
    // The seam filter reported the main line SEAM_FILTER late, i.e. that much further back.
    const unsigned long target = TURN_ADVANCE_TENTHS_MM + reverseCoast + SEAM_FILTER_TENTHS_MM;
    motionTarget = target > forwardCoast ? target - forwardCoast : 0;
    turnDirection = 1;
    turnForExit = true;
    turnForCorner = false;
    // The fork is clear of the shelf here; set the travel height before the spin (wheels stop meanwhile).
    // Cargo on the way to unloading travels at CARGO_TRAVEL_MS; an empty fork or an app return at the bottom.
    setLiftTarget(cargo == '1' && !returningByRequest ? CARGO_TRAVEL_MS : 0);
    if (liftCanFollow()) enter(EXIT_ADVANCE);
    else {
      exitPending = true;
      enter(TRAVEL_HEIGHT);
    }
    return;
  }
  // Hold the heading at the step's angle. Front left (counter-clockwise): the right wheel backs slower.
  updateReverseStep();
  const long target = reverseStep * static_cast<long>(REVERSE_HEADING_STEP_MS);
  const long tolerance = static_cast<long>(REVERSE_HEADING_TOL_MS);
  if (reverseHeading < target - tolerance) reverseSteer = 1;
  else if (reverseHeading > target + tolerance) reverseSteer = -1;
  wheelLeft = -(REVERSE_SPEED + reverseSteer * REVERSE_STEER);
  wheelRight = -(REVERSE_SPEED - reverseSteer * REVERSE_STEER);
  reverseOverrunDriving = overrun;
}
