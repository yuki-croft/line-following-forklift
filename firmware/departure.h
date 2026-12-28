#pragma once

// ---- Start departure ------------------------------------------------------------------------
// Leave the marker, run on 1 s along the tape (B B w, segment 0 has no branches), stop, then align
// with the pivot engine on B B w, the tracking position of segment 0. Turning right moves the tape
// across R, C, L: only the left sensor black -> turn left; otherwise turn right; nothing seen -> toward
// the side the tape was last seen on. If the centre runs off the tape it turns back.
static StartPhase startPhase = START_LEAVE_MARKER;
static unsigned long startStripeMs = 0, startPhaseAt = 0, startEntryMs = 0;
static uint8_t startClearSamples = 0;
static int8_t startSide = -1;
static bool startLatched = false;

// [설명] 출발 단계를 바꿉니다. 정렬 단계라면 선이 보이는 쪽으로 회전 방향을 정해 회전 엔진을 시작합니다.
static void setStartPhase(StartPhase phase) {
  startPhase = phase;
  startPhaseAt = now;
  if (phase == START_SCAN) {
    const int8_t direction = trackMask == TRACK_LEFT ? -1 : trackMask ? 1 : startSide;
    pivotBegin(direction, false, true, false);
    pivotSetTarget(TRACK_LEFT | TRACK_CENTER);
    report(direction > 0 ? REPORT_START_CHECK_RIGHT : REPORT_START_CHECK);
  }
}

// [설명] 출발 절차를 처음부터 시작하도록 변수들을 초기화합니다.
void beginStartDeparture() {
  leavingStartStripe = true;
  startSeenMask = 0;
  startClearSamples = 0;
  startStripeMs = now;
  startSide = -1;
  startLatched = false;
  setStartPhase(START_LEAVE_MARKER);
}

// [설명] 출발 정렬 결과 처리: 성공이면 일반 추적으로, 실패면 비상 정지.
static void finishStart(PivotResult result) {
  if (result == PIVOT_DONE) {
    leavingStartStripe = false;
    startSeenMask = TRACK_CENTER;
    report(REPORT_START_SEEN);
    reportStartResult(F("START C OK"));
  } else if (lineStale()) {
    stopLineRecovery(F("LF STALE"), STOP_LINE_STALE);
  } else {
    lineNotice = false;
    engageEmergency('L', STOP_START_LINE);
    reportStartResult(F("START NO LINE"));
  }
}

// [설명] 출발 절차를 단계별로 진행합니다. 비상 정지 후 재개됐다면 현재 단계를 다시 시작합니다.
static void tickStartDeparture() {
  if (!startLatched) {
    startLatched = true;
    startEntryMs = stateMs;
  } else if (stateMs != startEntryMs) {
    // TRACK was re-entered after an emergency resume: restart the current step.
    startEntryMs = stateMs;
    if (startPhase == START_LEAVE_MARKER) {
      startStripeMs = now;
      startClearSamples = 0;
    } else if (startPhase == START_RUN_OUT) setStartPhase(START_RUN_OUT);
    else setStartPhase(START_SETTLE);
  }
  if (startPhase == START_SCAN) {
    const PivotResult result = pivotTick();
    if (result != PIVOT_RUNNING) finishStart(result);
    return;
  }
  if (!lineDataFresh()) {
    startClearSamples = 0;
    if (lineStale()) stopLineRecovery(F("LF STALE"), STOP_LINE_STALE);
    return;
  }
  switch (startPhase) {
    case START_LEAVE_MARKER:
      if (now - startStripeMs >= START_STRIPE_EXIT_MS) {
        engageEmergency('T', STOP_START_MARKER);
        reportStartResult(F("START MARKER"));
        return;
      }
      if (lineFresh) startClearSamples = trackMask == TRACK_ALL ? 0 : startClearSamples + 1;
      if (startClearSamples >= START_MARKER_CLEAR_SAMPLES) setStartPhase(START_RUN_OUT);
      driveAlongLine(START_MARKER_SPEED, 0);
      return;
    case START_RUN_OUT: {
      if (trackMask == TRACK_ALL) {
        // Still on (or back on) the marker: keep leaving it under the marker time limit.
        startClearSamples = 0;
        startPhase = START_LEAVE_MARKER;
        driveAlongLine(START_MARKER_SPEED, 0);
        return;
      }
      if (now - startPhaseAt >= START_RUN_OUT_MS) {
        setStartPhase(START_SETTLE);
        return;
      }
      const uint8_t sides = trackMask & (TRACK_LEFT | TRACK_RIGHT);
      if (sides == TRACK_LEFT) startSide = -1;
      else if (sides == TRACK_RIGHT) startSide = 1;
      followLine(false, START_MARKER_SPEED);  // segment 0 has no branches: B B w
      return;
    }
    case START_SETTLE:
      if (now - startPhaseAt >= TURN_SETTLE_MS) setStartPhase(START_SCAN);
      return;
    default:
      return;
  }
}

// ---- Normal tracking ------------------------------------------------------------------------
// [설명] TRACK 상태의 매 바퀴 동작: 사건을 보고 주차/모서리 회전/분기 진입을 결정하고, 아무 사건이 없으면 라인 추적.
//        회전 직후 1.5cm 안의 사건은 무시합니다(회전하면서 생긴 가짜 패턴 방지).
void tickTrack() {
  if (leavingStartStripe) {
    tickStartDeparture();
    return;
  }
  if (lineDataFresh() && lineFresh) {
    RouteEvent event = observeRoute();
    const bool guarded = travelTenths(odometer - stateOdometer) < POST_TURN_GUARD_TENTHS_MM;
    // The park marker counts only after the 3 -> 0 corner of this trip: tracking B B w, the 0 -> 1 corner
    // square reads all black too, and a return chosen on segment 0 after the start must go round once.
    if (!guarded && event == EVENT_MARKER && route == RETURN && segment == 0 && homeSideEntered) {
      exitKind = returningByRequest ? 'x' : 'c';
      setLiftTarget(0);
      enter(PARK);
      return;
    }
    // Shelf sides (segments 1 and 3) have three left branches. Their crossings can look like a line
    // end, so a corner there counts only once all three branches are behind the robot.
    const bool shelfSide = segment & 1;
    // Tracking B B w (no-branch side, or after a shelf exit) the left sensor sits on the tape, so branches
    // cannot be seen or counted; the corner then needs left and centre white together, which a branch
    // never causes.
    if (bbwTracking() && event == EVENT_BRANCH) event = EVENT_NONE;
    if (!guarded && event == EVENT_CORNER && (bbwTracking() || !(shelfSide && junctions < 3))) {
      startAdvance(true, travelTenths(odometer - centerWhiteAt) + SEAM_FILTER_TENTHS_MM);
      return;
    }
    if (!guarded && event == EVENT_BRANCH && shelfSide) {
      const bool target = route != RETURN && segment == targetSegment();
      if (junctions >= 3) {
        if (target) {
          engageEmergency('N', STOP_BRANCH_COUNT);
          return;
        }
      } else ++junctions;
      if (target && junctions == targetJunction()) {
        startAdvance(false, SEAM_FILTER_TENTHS_MM);  // the filter reported the far edge late
        return;
      }
    }
  }
  followLine(false);
}
