#pragma once

// ================================================================================================
// Sensors
// ================================================================================================
// [설명] 수업 자료에 없는 부분의 설명 주석은 '// [설명]'으로 시작합니다.
//        analogRead(라인 센서), tone()+digitalRead(38kHz 적외선 감지)는 수업(빛·적외선 센서)에서 배운 방식입니다.
//        여기서는 그 위에 더해진 이동 평균, 이음매 필터, 비차단 적외선 측정을 설명합니다.

static unsigned long rearMs = 0;
static uint8_t rearBadSamples = 0;  // NEAR or UNKNOWN samples in a row
// [설명] 센서별 최근 측정값 3개를 담는 원형 버퍼(가장 오래된 값을 새 값으로 덮어씀)와 그 합계.
//        lineBlackVotes: 최근 3개 중 '검정'이었던 횟수(2번 이상이면 검정으로 판단 = 다수결).
static uint16_t lineSamples[3][LINE_AVERAGE_COUNT];
static uint16_t lineSums[3];
static uint8_t lineBlackVotes[3];
static uint8_t lineAverageCount = 0;
static uint8_t lineAverageIndex = 0;
static unsigned long lineSampleUs = 0;
// [설명] 이음매 필터 상태: 값이 바뀐 것을 처음 본 위치(seamStart)를 기억해 두고 일정 거리 뒤에 확정합니다.
static bool seamSeed = true, seamPending[3];
static unsigned long seamStart[3];
static bool irValid = false;
static bool irRunning = false;
static bool irMotionBurst = false;
static unsigned long irMs = 0;

// [설명] 라인 센서 값이 최근 8ms 안에 갱신된 '살아 있는' 값인지.
bool lineDataFresh() {
  return lineValid && now - lineMs < LINE_MAX_AGE_MS;
}

// [설명] 이동 평균을 처음부터 다시 쌓도록 비웁니다.
void resetLineAverage() {
  lineAverageCount = lineAverageIndex = 0;
  lineSums[LEFT] = lineSums[CENTER] = lineSums[RIGHT] = 0;
  lineBlackVotes[LEFT] = lineBlackVotes[CENTER] = lineBlackVotes[RIGHT] = trackMask = 0;
  lineValid = false;
}

// [설명] 라인 센서 읽기(1.5ms 간격, micros()로 시간 확인 → delay 없이 동작).
//          1) 너무 오래 못 읽었으면 평균을 초기화
//          2) analogRead로 3개 센서를 읽어 원형 버퍼에 넣고 합계·검정 표 갱신
//          3) 3개가 모이면 평균값(lineValue)과 검정 여부(black[]), 비트마스크(trackMask)를 계산
void sampleLines() {
  lineFresh = false;
  const unsigned long sampleUs = micros();
  const unsigned long interval = sampleUs - lineSampleUs;
  if (interval < LINE_SAMPLE_US) return;
  lineSampleUs = sampleUs;
  if (lineAverageCount == 0 || interval >= LINE_MAX_AGE_MS * 1000UL) {
    resetLineAverage();
    freshLineSamples = 0;
    if (measuringCalibration()) runCalibration.clearSamples();
    allBlackSamples = 0;
    resetRouteCandidates();
    black[LEFT] = black[CENTER] = black[RIGHT] = false;
    seamSeed = true;
  }
  for (uint8_t i = 0; i < 3; ++i) {
    const uint16_t sample = analogRead(PIN_LINE[i]);
    if (lineAverageCount == LINE_AVERAGE_COUNT) {
      const uint16_t outgoing = lineSamples[i][lineAverageIndex];
      lineSums[i] -= outgoing;
      if (outgoing >= RunCalibration::BLACK_MIN) --lineBlackVotes[i];
    }
    lineSamples[i][lineAverageIndex] = sample;
    lineSums[i] += sample;
    if (sample >= RunCalibration::BLACK_MIN) ++lineBlackVotes[i];
  }
  lineAverageIndex = (lineAverageIndex + 1) % LINE_AVERAGE_COUNT;
  if (lineAverageCount < LINE_AVERAGE_COUNT) ++lineAverageCount;
  if (lineAverageCount < LINE_AVERAGE_COUNT) return;

  lineMs = now;
  lineFresh = lineValid = true;
  trackMask = 0;
  for (uint8_t i = 0; i < 3; ++i) {
    lineValue[i] = lineSums[i] / LINE_AVERAGE_COUNT;
    // Seam filter: take a new black/white value only after it held for SEAM_FILTER of travel.
    const bool detected = lineBlackVotes[i] >= 2;
    if (seamSeed || detected == black[i]) {
      black[i] = detected;
      seamPending[i] = false;
    } else if (!seamPending[i]) {
      seamPending[i] = true;
      seamStart[i] = sensorMotion;
    } else if (travelTenths(sensorMotion - seamStart[i]) >= SEAM_FILTER_TENTHS_MM) {
      black[i] = detected;
      seamPending[i] = false;
    }
    if (black[i]) trackMask |= 1 << i;
  }
  seamSeed = false;
  if (measuringCalibration()) runCalibration.add(lineValue);
  if (freshLineSamples < 3) ++freshLineSamples;
  allBlackSamples = black[LEFT] && black[CENTER] && black[RIGHT] ? min(3, allBlackSamples + 1) : 0;
}

// [설명] 앱이 요청한 전방 적외선 테스트 결과를 기록하고 폰에 보고하도록 표시합니다.
static void finishFrontIrRequest(char level) {
  frontIrRequested = false;
  frontIrReport = level;
  report(REPORT_FRONT_IR);
}

// [설명] 전방 적외선(선반 감지)을 25ms마다 비차단 방식으로 측정합니다.
//          수업 코드는 tone(…, 8) 후 delay(1) 하고 바로 읽지만, 여기서는 tone을 켜 두고 loop가 1ms 이상 지난 뒤에
//          다음 바퀴에서 읽습니다(irPending). 그래서 기다리는 동안에도 다른 일을 계속할 수 있습니다.
//          선반 접근(APPROACH/CELL_PREP) 중에만 계속 측정하고, 연속 감지 횟수(frontHits)를 셉니다.
//          비상 정지 중에는 같은 시간 틀을 이용해 부저를 삐삐 울립니다.
void sampleFrontIr() {
  // Start the IR bursts while the fork is set at the shelf entrance, so approach has samples at once.
  const bool forMotion = state == APPROACH || state == CELL_PREP;
  if (!forMotion) {
    irValid = false;
    frontHits = 0;
  }
  if (state == EMERGENCY || (!forMotion && !frontIrRequested && (!irRunning || irMotionBurst))) {
    if (irRunning) noTone(PIN_IR_TX);
    irRunning = irPending = irValid = false;
    if (frontIrRequested) finishFrontIrRequest('-');
    if (state == EMERGENCY && now - irMs >= IR_PERIOD_MS && (now / 150) % 2 == 0 && now % 75 < IR_PERIOD_MS) {
      irMs = now;
      tone(PIN_BUZZER, 2000, IR_BURST_MS);
    }
    return;
  }
  if (irRunning && now - irMs >= IR_BURST_MS) {
    noTone(PIN_IR_TX);
    irRunning = false;
  }
  if (irPending && now - irMs >= 1) {
    if (irRunning) {
      const bool detected = digitalRead(PIN_FRONT_IR_RX) == LOW;
      if (forMotion && irMotionBurst) {
        frontDetected = detected;
        frontHits = detected ? (frontHits < 255 ? frontHits + 1 : 255) : 0;
        irValid = true;
        irSampleMs = now;
      }
      if (frontIrRequested) finishFrontIrRequest(detected ? '0' : '1');
    }
    irPending = false;
  }
  if ((!forMotion && !frontIrRequested) || now - irMs < IR_PERIOD_MS) return;
  irMs = now;
  // The AVR tone() duration calculation overflows at this frequency.
  tone(PIN_IR_TX, IR_FREQ_HZ);
  irMotionBurst = forMotion;
  irRunning = irPending = true;
}

void sampleRear() {
  if (now - rearMs < REAR_CHECK_MS) return;
  rearMs = now;
  // pulseIn() returns 0 both for a dead sensor and for an echo longer than the timeout
  // (nothing within ~50 cm). Only a missing echo start is UNKNOWN; a long echo is CLEAR.
  digitalWrite(PIN_US_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_US_TRIG, LOW);
  const unsigned long triggerUs = micros();
  while (digitalRead(PIN_US_ECHO) == LOW) {
    if (micros() - triggerUs >= ECHO_START_US) {
      rear = UNKNOWN;
      if (rearBadSamples < 255) ++rearBadSamples;
      nearTiming = false;
      return;
    }
  }
  const unsigned long riseUs = micros();
  while (digitalRead(PIN_US_ECHO) == HIGH && micros() - riseUs < MAX_ECHO_US) {}
  const unsigned long echo = micros() - riseUs;
  rear = echo <= REAR_NEAR_CM * 58 ? NEAR : CLEAR;
  if (rear == CLEAR) rearBadSamples = 0;
  else if (rearBadSamples < 255) ++rearBadSamples;
  if (rear != NEAR) nearTiming = false;
  else if (!nearTiming) {
    nearTiming = true;
    nearSince = now;
  }
}

bool rearClear() {
  return rear == CLEAR && now - rearMs < 2 * REAR_CHECK_MS;
}

// [설명] 전방 적외선 값이 최근 100ms 안에 측정된 유효한 값인지.
bool frontIrCurrent() {
  return irValid && now - irSampleMs < 100;
}

// Reversing: one stray NEAR or missing echo must not stop the wheels (stop-and-go). Stop after
// REAR_STOP_SAMPLES bad samples in a row, or when the sensor has not been read lately.
bool rearBlocked() {
  return rearBadSamples >= REAR_STOP_SAMPLES || now - rearMs >= 2 * REAR_CHECK_MS;
}
