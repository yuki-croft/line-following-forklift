#pragma once

// ================================================================================================
// Calibration
// ================================================================================================
// [설명] 수업 자료에 없는 부분의 설명 주석은 '// [설명]'으로 시작합니다.
//        앱의 'Q' 명령으로 시작하는 출발선 보정 절차를 관리합니다(측정 자체는 run_calibration.h).

static unsigned long calibrationStartedMs = 0;

// [설명] 지금 보정 측정 중인지.
bool measuringCalibration() {
  return calibrationSetup == CAL_READ_LINE;
}

// Start-line measurement only: the fixed BLACK_MIN threshold separates white and black well,
// so the separate white-floor measurement step was removed.

// [설명] 보정 단계를 바꾸고 폰에 알립니다.
void setCalibrationSetup(CalibrationSetup next) {
  calibrationSetup = next;
  report(REPORT_CAL_SETUP);
  report(REPORT_READY);
}

// [설명] 측정을 취소하고 '출발선에 놓아야 함' 단계로 되돌린 뒤 실패 이유를 알립니다.
void cancelCalibrationMeasurement(const __FlashStringHelper *reason) {
  if (!measuringCalibration()) return;
  runCalibration.active = false;
  setCalibrationSetup(CAL_NEED_LINE);
  reportNotice(reason);
}

// [설명] 보정 시작 조건(대기 상태, 허가 있음, 작업 없음, 저장 중 아님)을 확인하고, 모터를 멈춘 뒤 측정을 시작합니다.
void beginCalibrationMeasurement() {
  if ((state != INIT && state != WAIT) || !permitted() || stopRequested || startPending ||
      jobActive || requiresCheck || jobStore.fault || jobStore.writing || jobStore.record.phase != JOB_IDLE) {
    reportNotice(F("CAL FAIL BUSY"));
    report(REPORT_CAL_SETUP);
    return;
  }
  if (measuringCalibration()) {
    report(REPORT_CAL_SETUP);
    return;
  }
  manualHeld = false;
  wheelLeft = wheelRight = liftDrive = 0;
  applyOutputs();
  runCalibration.reset();
  resetLineAverage();
  calibrationStartedMs = now;
  setCalibrationSetup(CAL_READ_LINE);
}

// [설명] 측정 진행: 허가 끊김·시간 초과 시 실패, 12개 표본이 모이면 세 센서 모두 검정인지 확인 후 출발 준비(prepareAtStart).
void tickCalibrationSetup() {
  if (!measuringCalibration()) return;
  if (!permitted()) {
    cancelCalibrationMeasurement(F("CAL FAIL LINK"));
    return;
  }
  if (now - calibrationStartedMs >= CAL_MEASURE_TIMEOUT_MS) {
    cancelCalibrationMeasurement(F("CAL FAIL SAMPLES"));
    return;
  }
  if (runCalibration.count < RunCalibration::SAMPLE_COUNT) return;
  if (!runCalibration.measureStartLine() || allBlackSamples < 3) {
    cancelCalibrationMeasurement(F("CAL FAIL POSITION"));
    return;
  }
  runCalibration.active = true;
  setCalibrationSetup(CAL_READY);
  prepareAtStart();
}
