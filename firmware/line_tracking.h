#pragma once

// ================================================================================================
// LineTracking
// ================================================================================================
// [설명] 수업 자료에 없는 부분의 설명 주석은 '// [설명]'으로 시작합니다.
//        라인 센서 3개로 검은 테이프(폭 38mm)를 따라 달리는 라인 트레이싱 기능입니다(수업 자료에 없는 기능).

// Line following on 38 mm tape.

// [설명] N(가까운 쪽) 센서가 선에 닿았는지, 닿기 시작한 위치, 가운데 센서가 선을 다시 잡은 위치 등을 기억합니다.
//        lastSide: 선을 마지막으로 본 쪽(-1 왼쪽, 1 오른쪽). 선을 놓쳤을 때 그쪽으로 찾아갑니다.
static bool nearTouch = false;
static unsigned long touchOdometer = 0;
static unsigned long centerOdometer = 0;
static bool centerHeld = false;
static int8_t lastSide = 1;
static unsigned long recoveryAt = 0, recoveryOdometer = 0;
static bool recoveryReported = false;

// [설명] 주행계 원시값(속도 합 × ms)을 0.1mm 단위 거리로 바꿉니다.
//        실측 '속도 60에서 85mm/s'를 기준으로 비례 계산(좌우 합이라 200 × 60으로 나눔).
unsigned long travelTenths(unsigned long raw) {
  return raw * FORWARD_MM_PER_S / (200UL * LINE_BASE_SPEED);
}

unsigned long reverseTenths(unsigned long raw) {
  return raw * REVERSE_MM_PER_S / (200UL * LINE_BASE_SPEED);
}

// [설명] 기본 속도에 조향값을 왼쪽엔 더하고 오른쪽엔 빼서 방향을 틉니다(steer > 0 이면 오른쪽으로).
void driveAlongLine(int speed, int steer) {
  wheelLeft = speed + steer;
  wheelRight = speed - steer;
}

// [설명] 선을 되찾지 못했을 때 비상 정지하고 이유를 폰에 알립니다.
void stopLineRecovery(const __FlashStringHelper *reason, StopCause cause) {
  lineNotice = false;
  engageEmergency('L', cause);
  reportNotice(reason);
}

// [설명] 라인 센서 값이 300ms 이상 갱신되지 않음 = 센서 측정이 멈춘 이상 상황.
bool lineStale() {
  return !lineDataFresh() && now - lineMs >= LINE_STALE_LIMIT_MS;
}

// [설명] 라인 추적의 거리 기준점을 현재 위치로 다시 맞춥니다.
void resetLineFollow() {
  touchOdometer = centerOdometer = odometer;
  nearTouch = centerHeld = false;
}

// Main loop on a shelf side before the shelf work: LEFT-edge tracking (target L C R = w B B), N is the
// left sensor, F the right one. Sides without branches and a shelf side after the exit: B B w (mirrored).
// Shelf entry and approach use the same B B w target.
// The tape (3.8 cm) is narrower than the side sensors' span (4.5 cm), so all three black only happens on a crossing line (branch or marker): hold straight there.
// [설명] 한 바퀴 분량의 라인 추적. 테이프 가장자리를 따라가는 방식(에지 추적)입니다.
//          shelf=true: 선반 진입선 위(목표 B B w = 왼쪽·가운데 검정, 오른쪽 흰색)
//          mirror: 구간에 따라 기준 센서(N)를 왼쪽/오른쪽으로 바꿔, 같은 규칙을 좌우 반대로 씁니다.
//          선이 한쪽으로 밀리면 반대쪽으로 조금(TRACK_STEER), 많이 벗어나면 느리게 크게(TRACK_RECOVER_STEER) 꺾습니다.
//          가운데 센서가 선을 다시 잡고 1cm를 달린 뒤에야 순항 속도로 올립니다.
//          세 센서 모두 흰색이면 선을 놓친 것: 짧은 틈(이음매)은 직진, 그 뒤엔 마지막으로 본 쪽으로 호를 그리며 찾고,
//          일정 거리·시간 안에 못 찾으면 비상 정지합니다.
void followLine(bool shelf, int cruise) {
  if (!lineDataFresh()) {
    if (lineStale()) stopLineRecovery(F("LF STALE"), STOP_LINE_STALE);
    return;
  }
  // B B w sides (bbwTracking): the table is mirrored, N is the right sensor and the target is B B w
  // (left and centre on the tape), so the right sensor runs just outside the tape.
  const bool mirror = !shelf && bbwTracking();
  const int8_t nearDir = mirror ? 1 : -1;  // steer sign toward N (negative steers left)
  const bool n = black[mirror ? RIGHT : LEFT], c = black[CENTER], f = black[mirror ? LEFT : RIGHT];
  const uint8_t sides = trackMask & (TRACK_LEFT | TRACK_RIGHT);
  if (sides == TRACK_LEFT) lastSide = -1;
  else if (sides == TRACK_RIGHT) lastSide = 1;
  if (n != nearTouch) {
    nearTouch = n;
    touchOdometer = odometer;
  }

  if (trackMask) {
    if (lineRecovering) {
      lineRecovering = lineNotice = false;
      reportNotice(F("LF CENTER"));
      report(REPORT_STATUS);
      report(REPORT_ZONE);
    }
    if (c && !centerHeld) {
      centerHeld = true;
      centerOdometer = odometer;
    } else if (!c) centerHeld = false;
    int steer = 0, speed = START_MARKER_SPEED;
    if (shelf) {
      // Steer right until the left sensor joins the centre on the tape.
      if (c && !black[LEFT]) steer = TRACK_STEER;
      else if (!c && sides == TRACK_LEFT) {
        steer = -TRACK_RECOVER_STEER;
        speed = TRACK_CRAWL_SPEED;
      } else if (!c && sides == TRACK_RIGHT) {
        steer = TRACK_RECOVER_STEER;
        speed = TRACK_CRAWL_SPEED;
      }
    } else if (!n && !c && f) steer = -nearDir * TRACK_STEER;           // tape slid toward F
    else if (n && !c && !f) {                                      // far off, tape on the N side
      steer = nearDir * TRACK_RECOVER_STEER;
      speed = TRACK_CRAWL_SPEED;
    } else if (!n && c && !f) steer = nearDir * TRACK_STEER;      // tape slid toward N
    else if (n && c && !f && (mirror || travelTenths(odometer - touchOdometer) < SIDE_STEER_LIMIT_TENTHS_MM))
      steer = nearDir * TRACK_STEER;  // N touched: drift (or, on the left edge, a branch: steer only briefly)
    // w B B (target), B B B (crossing), B w B: straight.
    // Build up to cruise speed over the first centimetre after the centre is (re)acquired.
    if (c && travelTenths(odometer - centerOdometer) >= 100) speed = cruise;
    driveAlongLine(speed > cruise ? cruise : speed, steer);
    return;
  }

  // All white: the tape is lost. Arc slowly toward the side it was last seen on.
  centerHeld = false;
  if (!lineRecovering) {
    lineRecovering = true;
    recoveryAt = now;
    recoveryOdometer = odometer;
    recoveryReported = false;
    report(REPORT_STATUS);
  }
  if (!recoveryReported && now - recoveryAt >= 100) recoveryReported = lineNotice = true;
  const unsigned long distance = travelTenths(odometer - recoveryOdometer);
  if (distance >= (shelf ? SHELF_RECOVERY_TENTHS_MM : LINE_RECOVERY_TENTHS_MM) ||
      now - recoveryAt >= (shelf ? SHELF_RECOVERY_LIMIT_MS : LINE_RECOVERY_LIMIT_MS)) {
    stopLineRecovery(F("LF NO SIDE"), STOP_LINE_UNSEEN);
    return;
  }
  // A short gap (map seam) is bridged straight; only then arc toward the side last seen.
  if (distance < LINE_BRIDGE_TENTHS_MM) driveAlongLine(START_MARKER_SPEED, 0);
  else driveAlongLine(TRACK_CRAWL_SPEED, lastSide * TRACK_RECOVER_STEER);
}
