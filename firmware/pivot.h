#pragma once

// ================================================================================================
// Pivot
// ================================================================================================
// [설명] 수업 자료에 없는 부분의 설명 주석은 '// [설명]'으로 시작합니다.
//        제자리 회전(모서리·선반 진입·나가기·출발 정렬), 선반 접근, 후진 기능을 담당합니다.
//        수업의 turnLeft/turnRight처럼 바퀴를 서로 반대로 돌려 제자리 회전하지만, 정해진 시간만 도는 대신
//        센서로 선을 확인하며 멈출 위치를 정합니다.

// ---- Pivot engine ---------------------------------------------------------------------------
// Sensor driven: no calibrated angle times. Hand-laid tape bends, so every decision is taken from
// what the sensors see at that moment.
//  LEAVE : the spin starts on the line it is leaving (shelf entry/exit). Spin fast until the centre
//          sensor is off it. At a corner the sensors start past the tape end, so this passes at once.
//  SEEK  : spin fast; once the leading side sensor (R turning right, L turning left) touches the
//          target line, slow down. The centre turning black means the robot is on the target line.
//  ALIGN : spin slowly while the centre is on the line and stop as soon as L C R = white black white.
//          If the centre runs off the line first (overshoot), spin back the other way, slowly.
// Shelf entry holds a settled black-black-white window. While searching it uses both
// edges, when available, to return to the midpoint before checking at rest.
// Every mark is taken at the first sample of a confirmed run, and every sensor edge is late by the
// same seam-filter delay, so the middle is measured live without any calibrated angle time.
static constexpr uint8_t shelfWindow = TRACK_LEFT | TRACK_CENTER;
static unsigned long scanAt = 0, scanLeg = 0, verifyAt = 0, shelfSearchAt = 0;
static PivotPhase pivotPhase = PV_SEEK;
static int8_t pivotDirection = 1;
static uint8_t pivotHit = 0, pivotMiss = 0, pivotReversals = 0;
static bool pivotSlow = false, pivotSpinning = false;
// SEEK slows when the leading side sensor touches the target line. The shelf exit stays fast until the
// centre reaches it: its B B w stop lies about 40 deg further on.
static bool pivotSideSlow = true;
// ALIGN stops on this pattern: centre only (w B w) by default; the shelf exit uses B B w.
static uint8_t pivotTarget = TRACK_CENTER;
static unsigned long pivotSpin = 0, pivotMark = 0, pivotFrom = 0, pivotBackAt = 0, pivotBack = 0;

// Spin time (slow) the seam filter needs before it reports an edge.
// [설명] 느린 회전에서 이음매 필터가 변화를 확정하는 데 걸리는 시간(되돌기 거리 보정에 사용).
static const unsigned long PIVOT_FILTER_MS = static_cast<unsigned long>(SEAM_FILTER_TENTHS_MM) * 200UL *
                                             LINE_BASE_SPEED / FORWARD_MM_PER_S / (2UL * PIVOT_SLOW_SPEED);

// [설명] 선반용 목표 패턴(B B w)을 찾으러 좌우로 점점 넓게 흔들며 탐색을 시작합니다.
static void seekShelfWindow(int8_t fallback) {
  pivotDirection = (trackMask == TRACK_LEFT) ? -1 :
                   (trackMask == TRACK_CENTER || trackMask == TRACK_RIGHT ||
                    trackMask == (TRACK_CENTER | TRACK_RIGHT)) ? 1 : fallback;
  pivotPhase = PV_FIND_WINDOW;
  pivotHit = pivotMiss = 0;
  scanAt = pivotSpin;
  scanLeg = SHELF_SCAN_STEP_MS;
}

// [설명] 회전 엔진 시작. direction: 1=오른쪽, -1=왼쪽 / leaveFirst: 먼저 지금 선을 벗어남 /
//        slow: 처음부터 느리게 / center: 선반용 패턴의 가운데에 맞춰 멈춤.
void pivotBegin(int8_t direction, bool leaveFirst, bool slow, bool center) {
  pivotDirection = direction;
  pivotPhase = leaveFirst ? PV_LEAVE : PV_SEEK;
  pivotHit = pivotMiss = pivotReversals = 0;
  pivotSlow = slow;
  pivotSideSlow = true;
  pivotTarget = TRACK_CENTER;
  pivotSpinning = false;
  pivotSpin = 0;
  if (center) {
    shelfSearchAt = verifyAt = now;
    if (trackMask == shelfWindow) pivotPhase = PV_VERIFY;
    else seekShelfWindow(direction);
  }
}

// Stop pattern of the ALIGN phase for the pivot just begun (pivotBegin resets it to w B w).
// [설명] 정렬 단계에서 멈출 센서 패턴(비트마스크)을 지정합니다.
void pivotSetTarget(uint8_t mask) {
  pivotTarget = mask;
}

// [설명] 조건이 연속으로 6번 맞아야 true(잡음 한두 번에 속지 않도록). 처음 맞은 순간의 회전 시간도 기록합니다.
static bool confirm(uint8_t &count, bool condition) {
  if (condition && count == 0) pivotMark = pivotSpin;  // first sample of the run
  count = condition ? count + 1 : 0;
  return count >= PIVOT_CONFIRM_SAMPLES;
}

// Spin back to the middle of [pivotFrom, pivotMark] (both filter-late by the same delay).
// [설명] 목표 패턴이 보이기 시작한 지점과 끝난 지점의 가운데로 되돌아가도록 방향을 바꿉니다.
static void beginReturn() {
  const unsigned long middle = pivotFrom + (pivotMark - pivotFrom) / 2;
  pivotBack = pivotSpin - middle + PIVOT_FILTER_MS;
  pivotBackAt = pivotSpin;
  pivotDirection = -pivotDirection;
  pivotPhase = PV_RETURN;
}

// [설명] 회전 엔진 한 단계 실행. 회전 시간 한도(10초)를 넘기면 실패로 끝냅니다.
PivotResult pivotTick() {
  // Safety only: a spin that never meets a line is a fault, not a decision point.
  if (pivotSpinning) {
    if (wheelsDriven()) pivotSpin += elapsed;
    pivotSpinning = false;
  }
  if (pivotSpin >= PIVOT_GUARD_MS) return PIVOT_FAILED;
  if (pivotPhase >= PV_FIND_WINDOW && now - shelfSearchAt >= PIVOT_GUARD_MS) return PIVOT_FAILED;
  if (pivotPhase == PV_RETURN && pivotSpin - pivotBackAt >= pivotBack) {
    pivotPhase = PV_VERIFY;
    verifyAt = now;
    pivotHit = pivotMiss = 0;
  }
  if (pivotPhase == PV_VERIFY) {
    if (now - verifyAt < TIMED_TURN_SETTLE_MS) return PIVOT_RUNNING;
    if (lineDataFresh() && lineFresh) {
      if (confirm(pivotHit, trackMask == shelfWindow)) return PIVOT_DONE;
      if (confirm(pivotMiss, trackMask != shelfWindow)) seekShelfWindow(-pivotDirection);
    }
    return PIVOT_RUNNING;
  }
  if (!lineDataFresh()) return lineStale() ? PIVOT_FAILED : PIVOT_RUNNING;
  if (lineFresh) {
    const bool center = trackMask & TRACK_CENTER;
    const bool target = trackMask == pivotTarget;
    switch (pivotPhase) {
      case PV_LEAVE:
        if (confirm(pivotMiss, !center)) {
          pivotPhase = PV_SEEK;
          pivotMiss = 0;
        }
        break;
      case PV_SEEK:
        if (pivotSideSlow && (trackMask & (pivotDirection > 0 ? TRACK_RIGHT : TRACK_LEFT))) pivotSlow = true;
        if (confirm(pivotHit, center)) {
          pivotPhase = PV_ALIGN;
          pivotSlow = true;
          pivotFrom = pivotMark;  // centre sensor reached the line
          pivotHit = pivotMiss = 0;
        }
        break;
      case PV_ALIGN:
        if (confirm(pivotHit, target)) return PIVOT_DONE;
        if (confirm(pivotMiss, !center)) {
          // Ran off the line without seeing the centre-only state.
          if (++pivotReversals > PIVOT_MAX_REVERSALS) return PIVOT_FAILED;
          pivotDirection = -pivotDirection;
          pivotPhase = PV_SEEK;
          pivotHit = pivotMiss = 0;
        }
        break;
      case PV_FIND_WINDOW:
        if (confirm(pivotHit, trackMask == shelfWindow)) {
          pivotFrom = pivotMark;
          pivotPhase = PV_WINDOW;
          pivotMiss = 0;
        } else if (!pivotHit && pivotSpin - scanAt >= scanLeg) {
          pivotDirection = -pivotDirection;
          scanAt = pivotSpin;
          scanLeg = min(scanLeg + 2 * SHELF_SCAN_STEP_MS, SHELF_SCAN_MAX_LEG_MS);
        }
        break;
      case PV_WINDOW:
        if (confirm(pivotMiss, trackMask != shelfWindow)) beginReturn();
        else if (!pivotMiss && pivotSpin - pivotFrom >= SHELF_SCAN_STEP_MS) {
          pivotPhase = PV_VERIFY;
          verifyAt = now;
          pivotHit = 0;
          return PIVOT_RUNNING;
        }
        break;
      case PV_VERIFY:
      case PV_RETURN:
        break;
    }
  }
  const int speed = pivotSlow ? PIVOT_SLOW_SPEED : TURN_SPEED;
  wheelLeft = pivotDirection * speed;
  wheelRight = -pivotDirection * speed;
  pivotSpinning = true;
  return PIVOT_RUNNING;
}
