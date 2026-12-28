#pragma once

// ================================================================================================
// Jobs
// ================================================================================================
// [설명] 수업 자료에 없는 부분의 설명 주석은 '// [설명]'으로 시작합니다.
//        작업(상차 → 하차 → 복귀)의 시작·종료와, 상태 머신의 상태별 동작(tickState)을 담당합니다.

// [설명] 라인 센서 값이 최신이고 3번 이상 연속으로 측정됐는지(출발 위치 판단에 쓸 수 있는지).
bool startSamplingReady() {
  return lineDataFresh() && freshLineSamples >= 3;
}

// [설명] 사람이 지게차를 출발점에 다시 놓고 초기화('Y')해야 하는 상태인지.
bool needsInitialization() {
  return state == INIT || (state == EMERGENCY && manualRecovery);
}

// [설명] 출발을 막는 이유를 순서대로 검사해 첫 번째 이유 문구를 돌려줍니다. 문제가 없으면 nullptr(출발 가능).
//        NAK = 거절 응답(Negative AcKnowledge).
static const __FlashStringHelper *motionStartBlock() {
  if (jobStore.fault) return F("NAK STORAGE ERROR");
  if (!phoneFresh()) return F("NAK LINK LOST");
  if (stopRequested || state == EMERGENCY) return F("NAK STOP PENDING");
  if (!permitted()) return F("NAK NO PERMIT");
  if (state != WAIT) return F("NAK FORKLIFT NOT IDLE");
  if (!calibrated()) return F("NAK CALIBRATION");
  if (measuringCalibration()) return F("CAL FAIL BUSY");
  if (!startSamplingReady() || allBlackSamples < 3) {
    return F("NAK START POSITION");
  }
  return nullptr;
}

// [설명] 위 검사에 더해 초기화 필요 여부, 저장소 상태, 이미 진행 중인 작업이 있는지도 확인합니다.
const __FlashStringHelper *startBlock() {
  if (needsInitialization()) return F("NAK NEED INIT");
  if (jobStore.fault) return F("NAK STORAGE ERROR");
  if (jobStore.writing) return F("NAK SAVING RECORD");
  if (jobStore.record.phase != JOB_IDLE || jobActive || requiresCheck) return F("NAK JOB LOCKED");
  return motionStartBlock();
}

// [설명] 저장된 작업 기록과 짐 상태가 맞지 않거나 불확실하면 true → 사람이 앱에서 선반 상태를 확인해야 합니다.
//        (1 << 칸번호)로 해당 칸의 비트만 골라 '짐 있음'인지 확인합니다.
bool jobNeedsCargoCheck() {
  const JobRecord &record = jobStore.record;
  if (record.phase == JOB_IDLE || record.phase == JOB_CALIBRATING) return false;
  if (cargo == '1' || cargo == '?' || record.load >= 6 || record.unload >= 6) return true;
  const bool loadOccupied = record.loadMask & (1 << record.load);
  const bool unloadOccupied = record.unloadMask & (1 << record.unload);
  if (record.phase == JOB_ACTIVE) return !loadOccupied || unloadOccupied;
  if (record.phase == JOB_UNLOADED) return loadOccupied || !unloadOccupied;
  return true;
}

// [설명] 작업 기록을 지우고 칸 상태를 초기값으로 되돌린 뒤 EEPROM 저장을 시작합니다.
//        retainSelection=true면 같은 칸으로 다시 시도할 수 있게 선택을 남겨 둡니다.
void clearStoredJob(bool retainSelection) {
  selectedLoad = retainSelection ? jobStore.record.load : NO_CELL;
  selectedUnload = retainSelection ? jobStore.record.unload : NO_CELL;
  jobStore.record.load = jobStore.record.unload = NO_CELL;
  jobStore.record.phase = JOB_IDLE;
  // Every job may run again: all load cells full, all unload cells empty.
  jobStore.record.loadMask = CELL_MASK;
  jobStore.record.unloadMask = 0;
  requiresCheck = false;
  cargo = '0';
  jobStore.save();
  reportAllPhone();
}

// [설명] 출발점에 주차한 뒤 작업을 마무리합니다. 짐 상태 확인이 필요하면 INIT으로 가서 사람 확인을 기다립니다.
static void finishJobAtStart() {
  jobActive = false;
  runCalibration.reset();
  setCalibrationSetup(CAL_NEED_LINE);
  if (jobNeedsCargoCheck()) {
    requiresCheck = true;
    operatorClearedFork = false;
    enter(INIT);
    reportNotice(cargo == '1' ? F("CARGO ON FORK") : F("CARGO CHECK"));
    reportAllPhone();
    return;
  }
  clearStoredJob(returningByRequest && jobStore.record.phase == JOB_ACTIVE);
  enter(INIT);
}

// [설명] 저장이 끝난 작업을 실제로 시작: 경로·카운터를 초기화하고 출발선 떠나기를 시작한 뒤 TRACK 상태로.
static void startStoredJob() {
  jobActive = true;
  operatorClearedFork = false;
  loadCell = jobStore.record.load;
  unloadCell = jobStore.record.unload;
  junctions = segment = 0;
  returningByRequest = false;
  turnForCorner = turnForExit = exitPending = exitEdgeTracking = homeSideEntered = false;
  route = TO_LOAD;
  exitKind = '-';
  cargo = '0';
  beginStartDeparture();
  calibrationReportIndex = 0;
  report(REPORT_CALIBRATION);
  enter(TRACK);
  report(REPORT_JOB);
}

// [설명] 앱의 'S'(시작) 명령 처리: 조건 확인 → 새 작업 번호 발급 → 칸 기록 → EEPROM 저장 시작.
//        실제 출발은 저장이 끝난 뒤 tickJobStore()에서 합니다(기록이 남은 뒤에 움직이기 위해).
void requestStart() {
  if (const __FlashStringHelper *block = startBlock()) {
    reportNotice(block);
    if (state == WAIT && !startSamplingReady()) report(REPORT_READY);
    return;
  }
  if (selectedLoad == NO_CELL || selectedUnload == NO_CELL) {
    reportNotice(F("NAK SELECT CELLS"));
    return;
  }
  if (++jobStore.record.id == 0) ++jobStore.record.id;
  jobStore.record.load = selectedLoad;
  jobStore.record.unload = selectedUnload;
  jobStore.record.phase = JOB_ACTIVE;
  exitKind = '-';
  startPending = true;
  jobStore.save();
  report(REPORT_READY);
}

// [설명] EEPROM 저장을 1바이트씩 진행하고, 저장이 끝나면 폰에 결과를 보고하며 대기 중이던 작업을 출발시킵니다.
void tickJobStore() {
  const bool wasWriting = jobStore.writing;
  jobStore.tick();
  if (jobStore.writing) return;
  if (wasWriting) {
    report(REPORT_READY);
    report(REPORT_OCCUPANCY);
    report(REPORT_JOB);
    report(REPORT_RECOVERY);
    report(REPORT_STATUS);
  }
  if (discardLegacyCalibration && !startPending) {
    discardLegacyCalibration = false;
    clearStoredJob();
    return;
  }
  if (!startPending) return;
  startPending = false;
  if (const __FlashStringHelper *block = motionStartBlock()) {
    clearStoredJob(true);
    reportNotice(block);
    return;
  }
  startStoredJob();
}

// [설명] 출발점에서 출발 준비: 남은 작업 기록을 정리하고, 리프트 위치를 0(맨 아래)으로 보고 WAIT 상태로 갑니다.
void prepareAtStart() {
  if (!jobStore.fault && jobStore.record.phase != JOB_IDLE) {
    runCalibration.reset();
    setCalibrationSetup(CAL_NEED_LINE);
    requiresCheck = jobNeedsCargoCheck();
    if (!requiresCheck) {
      const bool retry = jobStore.record.phase == JOB_ACTIVE;
      exitKind = retry ? '-' : 'c';
      clearStoredJob(retry);
      reportNotice(retry ? F("JOB READY TO RETRY") : F("JOB ALREADY UNLOADED"));
    }
  }
  jobActive = false;
  liftPos = liftTarget = 0;
  manualMs = 0;
  operatorClearedFork = true;
  enter(WAIT);
  reportAllPhone();
}
