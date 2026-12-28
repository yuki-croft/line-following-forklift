#pragma once

// ---- Turns ----------------------------------------------------------------------------------
// Corner (right): spin for the measured 90 deg time (test/turn_right_90) with the same wheel outputs
// as that test, stop, then check w B B (searching slowly if needed).
// Shelf entry (left): spin with the test/turn_left_90 outputs; once the centre has left the main line,
// B B w seen twice in a row stops the spin at once (SHELF_TURN_LIMIT_MS only limits it).
// The loop keeps running meanwhile (sensors, safety, phone).
// After the target is found the robot nudges forward and checks again:
//   corner : CORNER_NUDGE_COUNT times forward CORNER_NUDGE_MS, stop CORNER_NUDGE_SETTLE_MS, w B B?
//   shelf  : stop TURN_SETTLE_MS, forward SHELF_NUDGE_MS, stop SHELF_NUDGE_SETTLE_MS, B B w? (once)
// A failed check searches slowly; a shelf search that succeeds after its nudge goes on to the shelf.
// Shelf exit (right, after reversing out) keeps the sensor-driven pivot.
static TimedPhase timedPhase = TIMED_SPIN;
static unsigned long timedSpin = 0, timedStopAt = 0, nudgeDriven = 0;
static uint8_t nudgeCount = 0, spinHits = 0, spinWhite = 0;
static bool spinLeftLine = false;  // shelf entry: the centre has left the main line
static bool timedSpinning = false, timedTurn = false;
static constexpr uint8_t cornerTarget = TRACK_CENTER | TRACK_RIGHT;  // w B B: left-edge tracking position

// [설명] 회전 후 맞아야 할 센서 패턴: 모서리는 w B B, 선반 진입은 B B w.
static uint8_t turnTarget() {
  return turnForCorner ? cornerTarget : shelfWindow;
}

// Target found: nudge forward and check again, or finish once the nudges are done.
// [설명] 목표 패턴을 찾았을 때: 정해진 횟수만큼 조금 전진하며 다시 확인하고, 다 끝나면 성공.
static PivotResult turnAligned() {
  if (nudgeCount >= (turnForCorner ? CORNER_NUDGE_COUNT : SHELF_NUDGE_COUNT)) return PIVOT_DONE;
  ++nudgeCount;
  nudgeDriven = 0;
  // The shelf spin stops the moment B B w is seen: stand still briefly before driving forward.
  timedPhase = turnForCorner ? TIMED_NUDGE : TIMED_PRE_NUDGE;
  timedStopAt = now;
  return PIVOT_RUNNING;
}

// Not on the target: search slowly.
// [설명] 목표 패턴이 아닐 때: 센서 상태로 덜 돌았는지/더 돌았는지 판단해 느린 회전 탐색을 시작합니다.
static PivotResult turnSearch() {
  timedPhase = TIMED_SEARCH;
  if (turnForCorner) {
    // Turning right moves the tape across R, then C, then L. Tape on L, or on C without R: turned too
    // far, come back left. Only R, or nothing: not far enough, keep turning right.
    const int8_t direction = black[LEFT] || (black[CENTER] && !black[RIGHT]) ? -1 : 1;
    reportNotice(F("CORNER SEARCH"));
    pivotBegin(direction, false, true, false);
    pivotTarget = cornerTarget;
  } else {
    // Only the right sensor black: turned too far, go back; otherwise keep turning left. The window
    // search picks its own direction from the sensors when it sees the tape.
    const bool overshoot = black[RIGHT] && !black[LEFT];
    reportNotice(F("SHELF SEARCH"));
    pivotBegin(overshoot ? -turnDirection : turnDirection, false, true, true);
  }
  return PIVOT_RUNNING;
}

// [설명] 회전 시작: 모서리·선반 진입은 시간 기반 회전, 선반 나가기는 센서 기반 회전 엔진을 사용합니다.
void startTurn() {
  timedTurn = !turnForExit;
  if (timedTurn) {
    timedPhase = TIMED_SPIN;
    timedSpin = 0;
    nudgeCount = spinHits = spinWhite = 0;
    spinLeftLine = false;
    timedSpinning = false;
  } else {
    // Exit: leave the shelf line first, then stop with left and centre on the main line (B B w),
    // the position the following left+centre tracking holds. Turning right with the axle over the main
    // line centre: R meets it at about 30 deg, C at about 57 deg, B B w comes at about 96 deg. Fast until
    // C, slow only from there (about 40 deg instead of 66 deg slow).
    pivotBegin(turnDirection, true, false, false);
    pivotTarget = TRACK_LEFT | TRACK_CENTER;
    pivotSideSlow = false;
  }
  enter(TURN);
}

// True while a measured-time spin runs. The lift waits so the wheels turn exactly as in the test sketches.
bool timedSpinActive() {
  return state == TURN && timedTurn && timedPhase == TIMED_SPIN;
}

// Smallest wheel value whose trimmed pulse offset (value * trim / 100) equals pulse.
// [설명] applyOutputs()에서 곱해질 좌우 보정 비율을 미리 되돌려, 테스트 스케치와 똑같은 펄스가 나가게 합니다.
static int untrim(int pulse, int trim) {
  return (pulse * 100 + trim - 1) / trim;
}

// [설명] 시간 기반 회전 한 단계 실행. 바퀴가 실제로 돈 시간만 세므로, 허가가 잠깐 끊겨 멈춰도 회전량이 틀어지지 않습니다.
static PivotResult tickTimedTurn() {
  if (timedSpinning) {
    // Count only time the wheels really turned (a lapsed permit stops them without ending the turn).
    if (wheelsDriven()) {
      if (timedPhase == TIMED_NUDGE) nudgeDriven += elapsed;
      else timedSpin += elapsed;
    }
    timedSpinning = false;
  }
  const bool right = turnDirection > 0;
  switch (timedPhase) {
    case TIMED_SPIN:
      if (!turnForCorner && lineDataFresh() && lineFresh) {
        // Shelf entry. The centre must be off the main line twice in a row (a seam can flip one
        // sample), then B B w twice in a row stops the spin.
        if (!spinLeftLine) {
          spinWhite = black[CENTER] ? 0 : spinWhite + 1;
          if (spinWhite >= LINE_CONFIRM_SAMPLES) spinLeftLine = true;
        }
        spinHits = spinLeftLine && trackMask == shelfWindow ? spinHits + 1 : 0;
        if (spinHits >= LINE_CONFIRM_SAMPLES) return turnAligned();
      }
      if (timedSpin < (turnForCorner ? TURN_RIGHT_90_MS : SHELF_TURN_LIMIT_MS)) {
        // Exactly the pulses of the test sketches (1500 +/- TURN_SPEED * PCT / 100), undoing the wheel trims.
        if (right) {
          wheelLeft = untrim(TURN_SPEED * TURN_RIGHT_LEFT_PCT / 100, LEFT_FORWARD_PCT);
          wheelRight = -untrim(TURN_SPEED * TURN_RIGHT_RIGHT_PCT / 100, RIGHT_REVERSE_PCT);
        } else {
          wheelLeft = -untrim(TURN_SPEED * TURN_LEFT_LEFT_PCT / 100, LEFT_REVERSE_PCT);
          wheelRight = untrim(TURN_SPEED * TURN_LEFT_RIGHT_PCT / 100, RIGHT_FORWARD_PCT);
        }
        timedSpinning = true;
        return PIVOT_RUNNING;
      }
      // Corner: measured time done. Shelf entry: the limit ran out without B B w.
      timedPhase = TIMED_SETTLE;
      timedStopAt = now;
      return PIVOT_RUNNING;
    case TIMED_SETTLE:
      if (now - timedStopAt < TIMED_TURN_SETTLE_MS) return PIVOT_RUNNING;
      if (!lineDataFresh()) return lineStale() ? PIVOT_FAILED : PIVOT_RUNNING;
      return trackMask == turnTarget() ? turnAligned() : turnSearch();
    case TIMED_SEARCH: {
      const PivotResult result = pivotTick();
      return result == PIVOT_DONE ? turnAligned() : result;
    }
    case TIMED_PRE_NUDGE:
      if (now - timedStopAt >= TURN_SETTLE_MS) timedPhase = TIMED_NUDGE;
      return PIVOT_RUNNING;
    case TIMED_NUDGE:
      if (nudgeDriven < (turnForCorner ? CORNER_NUDGE_MS : SHELF_NUDGE_MS)) {
        wheelLeft = wheelRight = LINE_BASE_SPEED;
        timedSpinning = true;
        return PIVOT_RUNNING;
      }
      timedPhase = TIMED_NUDGE_SETTLE;
      timedStopAt = now;
      return PIVOT_RUNNING;
    case TIMED_NUDGE_SETTLE:
      // Long enough for the seam filter to report the last sensor change at rest (about 0.19 s).
      if (now - timedStopAt < (turnForCorner ? CORNER_NUDGE_SETTLE_MS : SHELF_NUDGE_SETTLE_MS)) return PIVOT_RUNNING;
      if (!lineDataFresh()) return lineStale() ? PIVOT_FAILED : PIVOT_RUNNING;
      return trackMask == turnTarget() ? turnAligned() : turnSearch();
  }
  return PIVOT_FAILED;
}
// [설명] TURN 상태 처리: 회전이 끝나면 종류에 따라 다음 구간 추적(모서리) / 출발점·하차로 이동(나가기) / 선반 높이 맞추기(진입).
void tickTurn() {
  if (!lineDataFresh() && lineStale()) {
    stopLineRecovery(F("LF STALE"), STOP_LINE_STALE);
    return;
  }
  const PivotResult result = timedTurn ? tickTimedTurn() : pivotTick();
  if (result == PIVOT_RUNNING) return;
  if (result != PIVOT_DONE) {
    if (lineStale()) stopLineRecovery(F("LF STALE"), STOP_LINE_STALE);
    else {
      engageEmergency('T', STOP_TURN_LINE);
      reportNotice(F("TURN NO WINDOW"));
    }
    return;
  }
  if (turnForCorner) {
    turnForCorner = false;
    exitEdgeTracking = false;  // back to left-edge tracking on the new side
    segment = (segment + 1) % 4;
    if (segment == 0) homeSideEntered = true;  // the park marker lies ahead on this side
    junctions = 0;
    enter(TRACK);
  } else if (turnForExit) {
    // The fork was lowered (cargo) or is still lowering (empty) since the reverse ended.
    turnForExit = false;
    exitEdgeTracking = true;  // follow with left and centre on the tape until the next corner
    route = returningByRequest || cargo == '2' ? RETURN : TO_UNLOAD;
    enter(TRACK);
  } else {
    // Facing the shelf with the cargo low; the next state sets the shelf height.
    enter(CELL_PREP);
  }
}
