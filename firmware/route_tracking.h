#pragma once

// ================================================================================================
// RouteTracking
// ================================================================================================
// [설명] 수업 자료에 없는 부분의 설명 주석은 '// [설명]'으로 시작합니다.
//        맵 위에서 현재 위치를 판단하는 경로 인식 기능입니다. 센서 패턴으로 '사건'을 찾아냅니다.
//          맵 = 사각형 루프 4개 구간(segment 0~3). 1번·3번 구간에는 왼쪽으로 갈라지는 선반 분기선이 3개씩 있음.
//          분기(BRANCH)를 세어 목표 칸을 찾고, 모서리(CORNER)에서 오른쪽으로 돌고, 표시줄(MARKER)에서 주차합니다.

// ---- Route events on 38 mm tape ---------------------------------------------------------------
// Tracking position: w B B (left edge) on a shelf side before the shelf work, so its left branches
// can be counted; B B w (left and centre on the tape) on the sides without branches (segments 0 and 2)
// and on a shelf side after the shelf exit.
// Left branch : L and C black together for 2.0-8.0 cm, reported when L turns white at its far edge.
// Right corner: the tape ends. w B B: C and R turn white within CORNER_SYNC (all white).
//               B B w: L and C turn white within CORNER_SYNC. Drifting off sideways instead turns
//               the sensors white one after another, far more than CORNER_SYNC apart.
// Marker      : all three black for MARKER_CONFIRM (a wide cross stripe).

static bool leftRun = false, leftRunClean = false, centerWhite = false, leftWhite = false, rightWhite = false,
            allRun = false;
static unsigned long leftRunStart = 0, centerWhiteAt = 0, leftWhiteAt = 0, rightWhiteAt = 0, allRunStart = 0;

// [설명] B B w(왼쪽·가운데 검정) 기준으로 따라갈 구간인지: 짝수 구간(분기 없음)이거나 선반에서 막 나온 경우.
//        segment & 1: 홀수인지 검사(비트 연산).
bool bbwTracking() {
  return exitEdgeTracking || !(segment & 1);
}

// [설명] 사건 판단용 중간 기록을 모두 지웁니다(상태가 바뀌거나 센서 값이 끊겼을 때).
void resetRouteCandidates() {
  leftRun = leftRunClean = centerWhite = leftWhite = rightWhite = allRun = false;
  resetLineFollow();
}

// [설명] 현재 센서 상태로 사건을 판단합니다.
//          분기: 왼쪽 센서가 검정인 구간 길이가 2~8cm이고 그동안 가운데도 계속 검정이었으면 분기선.
//          모서리: 센서들이 거의 동시에(1cm 이내) 흰색으로 바뀌면 선이 끝난 것(옆으로 미끄러진 것과 구별).
//          표시줄: 세 센서 모두 검정이 1cm 이상 계속되면 넓은 가로줄.
static RouteEvent observeRoute() {
  RouteEvent event = EVENT_NONE;
  const bool l = black[LEFT], c = black[CENTER], r = black[RIGHT];

  // Left branch run. A lost centre during the run disqualifies it.
  if (l && !leftRun) {
    leftRun = leftRunClean = true;
    leftRunStart = odometer;
  }
  if (leftRun) {
    if (!c) leftRunClean = false;
    if (!l) {
      leftRun = false;
      const unsigned long length = travelTenths(odometer - leftRunStart);
      if (leftRunClean && length >= BRANCH_MIN_TENTHS_MM && length <= BRANCH_MAX_TENTHS_MM) event = EVENT_BRANCH;
    }
  }

  // Line end. Remember where the centre turned white; all white soon after is a corner.
  if (!c && !centerWhite) {
    centerWhite = true;
    centerWhiteAt = odometer;
  } else if (c) centerWhite = false;
  if (!l && !leftWhite) {
    leftWhite = true;
    leftWhiteAt = odometer;
  } else if (l) leftWhite = false;
  if (!r && !rightWhite) {
    rightWhite = true;
    rightWhiteAt = odometer;
  } else if (r) rightWhite = false;
  const bool centerSync = centerWhite && travelTenths(odometer - centerWhiteAt) <= CORNER_SYNC_TENTHS_MM;
  if (bbwTracking()) {
    // B B w: left and centre leave the tape end together; the right sensor may be on the corner's
    // new tape, so it need not be white. Still moving over from w B B after a corner (left already
    // white): centre and right leaving together also count, as on a w B B side.
    const bool leftSync = leftWhite && travelTenths(odometer - leftWhiteAt) <= CORNER_SYNC_TENTHS_MM;
    const bool rightSync = rightWhite && travelTenths(odometer - rightWhiteAt) <= CORNER_SYNC_TENTHS_MM;
    if (!l && !c && centerSync && (leftSync || (!r && rightSync))) event = EVENT_CORNER;
  } else if (!l && !c && !r && centerSync) event = EVENT_CORNER;

  // Marker: all black long enough.
  if (l && c && r) {
    if (!allRun) {
      allRun = true;
      allRunStart = odometer;
    }
    if (travelTenths(odometer - allRunStart) >= MARKER_CONFIRM_TENTHS_MM) event = EVENT_MARKER;
  } else allRun = false;
  return event;
}

// [설명] 목표 구간: 상차는 1번, 하차는 3번 구간.
static uint8_t targetSegment() {
  return route == TO_LOAD ? 1 : 3;
}

// [설명] 목표 분기 번호: 칸 번호를 3으로 나눈 나머지(열 위치)로 몇 번째 분기에서 들어갈지 계산합니다.
static uint8_t targetJunction() {
  // Rack labels run from bottom to top. Approach the load side from below and the unload side from above.
  return route == TO_LOAD ? 1 + loadCell % 3 : 3 - unloadCell % 3;
}

// Drive forward until the axle is over the crossing centre, then settle and turn.
// alreadyTenths: travel since the sensors left the crossing's far edge.
// [설명] 교차점을 지나친 뒤 바퀴 축이 교차점 중심에 오도록 더 갈 거리를 계산하고 ADVANCE 상태로 들어갑니다.
//        (센서가 바퀴보다 3.5cm 앞에 있어서, 센서가 선을 본 뒤에도 조금 더 가야 제자리 회전이 선 위에서 됩니다.)
//        선반 분기라면 빈 포크의 높이를 미리 목표 칸 높이로 맞춰 둡니다.
static void startAdvance(bool corner, unsigned long alreadyTenths) {
  turnForCorner = corner;
  turnForExit = false;
  turnDirection = corner ? 1 : -1;
  const unsigned long coast = static_cast<unsigned long>(FORWARD_MM_PER_S) * FORWARD_BRAKE_MS / 100;
  const unsigned long done = alreadyTenths + coast;
  const unsigned long advance = TURN_ADVANCE_TENTHS_MM + TURN_EXTRA_TENTHS_MM;
  motionTarget = advance > done ? advance - done : 0;
  shelfExtraDriving = false;
  shelfExtraDrivenMs = 0;
  advanceOdometer = odometer;
  // Cell height is reached after the turn into the branch (CELL_PREP). An empty fork starts now.
  if (!corner) {
    const bool upper = isUpper(route == TO_LOAD ? loadCell : unloadCell);
    if (route == TO_LOAD) setLiftTarget(upper ? UPPER_PICK_APPROACH_MS : LOWER_PICK_APPROACH_MS);
    else setLiftTarget(upper ? UPPER_SHELF_APPROACH_MS : LOWER_UNLOAD_APPROACH_MS);
  }
  enter(ADVANCE);
}
