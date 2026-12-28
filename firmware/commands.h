#pragma once

// ================================================================================================
// Commands
// ================================================================================================
// [설명] 수업 자료에 없는 부분의 설명 주석은 '// [설명]'으로 시작합니다.
//        블루투스로 앱(센터 보드 경유)의 명령을 받고, 지게차 상태를 문자열로 보고하는 파일입니다.
// [설명] util/atomic.h: ATOMIC_BLOCK 매크로 제공. 그 안의 코드는 인터럽트에 끊기지 않고 한 번에 실행됩니다.

// [설명] 응답 창: 앱 신호를 받은 뒤 110ms 동안만 답장을 보냄 / 수신이 8ms 조용해진 뒤에 보냄(송수신 충돌 방지).
constexpr unsigned long PHONE_REPLY_WINDOW_MS = 110, PHONE_RX_QUIET_MS = 8;
constexpr unsigned long LINK_REPORT_MS = 1000, LINE_REPORT_MS = 1000;

static FrameReader input;
// [설명] 보낼 보고 목록(비트마다 보고 종류 하나). 같은 보고를 여러 번 요청해도 한 번만 보냅니다.
static uint32_t pendingReports = 0;
static bool resumeAccepted = false;
static uint8_t resumeId = 0;
static uint8_t resumeIncident = 0;
static char resumeKind = '\0';
static bool phoneHeard = false;
static bool linkWasFresh = false;
static bool readyWas = false;
static bool replyScheduled = false;
static unsigned long lastPhone = 0;
static unsigned long lastPhoneByte = 0;
static unsigned long replyStart = 0;
static unsigned long lastTx = 0;
static unsigned long lastLinkReport = 0;
static unsigned long lastLineReport = 0;
// [설명] 지금 보내고 있는 한 줄과 그 위치. 한 번에 1글자씩 보내서 loop가 오래 멈추지 않게 합니다.
static char phoneLine[28];
static char actionReply[14];
static uint8_t phoneIndex = 0;
static uint8_t phoneLength = 0;
static bool actionIsStop = false;
static const __FlashStringHelper *notice = nullptr;
static const __FlashStringHelper *startResult = nullptr;
static uint16_t rejectedLine[3];
static uint8_t rejectedCount = 0;
static char rejectedReason = 'U';

// [설명] 앱 신호('V' 또는 'K')를 최근 600ms 안에 받았는지(연결 유지 확인).
bool phoneFresh() {
  return phoneHeard && now - lastPhone < PERMIT_TIMEOUT_MS;
}

// [설명] 보고 종류에 해당하는 비트를 켜서 '보낼 목록'에 올립니다.
void report(PhoneReport kind) {
  pendingReports |= uint32_t(1) << kind;
}

void reportNotice(const __FlashStringHelper *text) {
  notice = text;
  report(REPORT_NOTICE);
}

void reportStartResult(const __FlashStringHelper *text) {
  startResult = text;
  report(REPORT_START_RESULT);
}

// [설명] 앱 화면을 새로 고치는 데 필요한 보고를 전부 목록에 올립니다.
void reportAllPhone() {
  report(REPORT_LINK);
  report(REPORT_LINK_DETAIL);
  report(REPORT_EMERGENCY);
  if (state == EMERGENCY) report(REPORT_STOP_CAUSE);
  if (stopRequested) report(REPORT_STOP_PENDING);
  report(REPORT_RECOVERY);
  report(REPORT_OCCUPANCY);
  report(REPORT_JOB);
  report(REPORT_SELECTION);
  report(REPORT_READY);
  report(REPORT_CAL_SETUP);
  report(REPORT_ZONE);
  report(REPORT_STATUS);
  if (runCalibration.active && jobActive) {
    calibrationReportIndex = 0;
    report(REPORT_CALIBRATION);
  }
}

// [설명] 출발 위치가 맞지 않을 때 현재 라인 센서 값과 이유를 앱에 보내 원인을 볼 수 있게 합니다.
static void reportStartPosition() {
  for (uint8_t i = 0; i < 3; ++i) rejectedLine[i] = lineValue[i];
  rejectedCount = allBlackSamples;
  rejectedReason = !lineValid ? 'U' : !lineDataFresh() ? 'F' : 'B';
  reportNotice(F("NAK START POSITION"));
  report(REPORT_POSITION);
}

// [설명] 정지/재개/복귀 명령에 대한 응답 문구('STOPPED 0A' 등)를 만듭니다.
//        PSTR/strcpy_P: 플래시 메모리에 있는 문구를 RAM 버퍼로 복사(RAM 절약).
static void queueActionReply(char kind, uint8_t id, bool accepted) {
  if (actionIsStop && kind != 'H') return;
  actionIsStop = kind == 'H';
  const char *prefix = !accepted ? PSTR("NAK ") :
    kind == 'H' ? PSTR("STOPPED ") : kind == 'G' ? PSTR("RESUMED ") : PSTR("RETURNING ");
  strcpy_P(actionReply, prefix);
  const uint8_t prefixLength = strlen(actionReply);
  writeHex(actionReply + prefixLength, id, 2);
  actionReply[prefixLength + 2] = '\0';
  report(REPORT_ACK);
}

// [설명] 앱이 'K'(허가 취소)를 보냈을 때: 허가를 끄고, 움직이던 중이면 비상 정지합니다.
static void revokePermit() {
  heardPermit = false;
  manualHeld = false;
  if (measuringCalibration()) cancelCalibrationMeasurement(F("CAL FAIL LINK"));
  if (state != INIT && state != WAIT && state != EMERGENCY) engageEmergency('B');
  applyOutputs();
}

// [설명] 여러 글자 명령(@로 시작) 처리:
//          @Hxx      : 비상 정지(xx = 명령 번호)
//          @Gxxyy/@Xxxyy : 재개/복귀 (yy = 몇 번째 비상 정지에 대한 것인지). 같은 명령이 다시 오면 같은 답만 보냄
//          @Mnnnnab  : 작업 nnnn의 상차칸 a·하차칸 b 짐 상태(0/1)를 사람이 확인해 알려 줌
static void handlePhoneFrame() {
  const char *data = input.data;
  const uint8_t length = input.length;
  uint16_t id, incident;
  if (data[0] == 'H' && length == 3 && readHex(data + 1, 2, id)) {
    engageEmergency('C');
    stopRequested = false;
    queueActionReply('H', id, true);
    if (!replyScheduled || now - replyStart >= PHONE_REPLY_WINDOW_MS) {
      replyStart = now;
      replyScheduled = true;
    }
    return;
  }
  if ((data[0] == 'G' || data[0] == 'X') && length == 5 &&
      readHex(data + 1, 2, id) && readHex(data + 3, 2, incident)) {
    if (!permitted() || stopRequested || jobStore.writing) {
      queueActionReply(data[0], id, false);
      return;
    }
    if (resumeRecorded && id == resumeId && incident == resumeIncident && data[0] == resumeKind) {
      queueActionReply(data[0], id, resumeAccepted);
      return;
    }
    resumeRecorded = true;
    resumeId = id;
    resumeIncident = incident;
    resumeKind = data[0];
    resumeAccepted = incident == emergencyId && allowRecovery(data[0]);
    if (resumeAccepted) recover(data[0]);
    queueActionReply(data[0], id, resumeAccepted);
    report(REPORT_EMERGENCY);
    return;
  }
  if (data[0] == 'M' && length == 7 && readHex(data + 1, 4, id) &&
      id == jobStore.record.id && requiresCheck && jobStore.record.phase != JOB_IDLE &&
      state == WAIT && operatorClearedFork && startSamplingReady() && allBlackSamples >= 3 &&
      phoneFresh() && permitted() && !stopRequested &&
      !jobStore.writing && !jobStore.fault &&
      (data[5] == '0' || data[5] == '1') && (data[6] == '0' || data[6] == '1')) {
    const uint8_t loadBit = 1 << jobStore.record.load;
    const uint8_t unloadBit = 1 << jobStore.record.unload;
    jobStore.record.loadMask = (jobStore.record.loadMask & ~loadBit) | (data[5] == '1' ? loadBit : 0);
    jobStore.record.unloadMask = (jobStore.record.unloadMask & ~unloadBit) | (data[6] == '1' ? unloadBit : 0);
    clearStoredJob();
    return;
  }
  reportNotice(F("NAK STATE"));
}

// [설명] 한 글자 명령 처리:
//          V 허가 / K 허가 취소 / R 전체 상태 요청 / S 작업 시작 / I 전방 적외선 테스트 / Q 출발선 보정
//          L 수동 리프트 내리기(누르는 동안) / Y 출발점 초기화 / 1~6 상차 칸 선택 / A~F 하차 칸 선택
static void handlePhoneByte(char c) {
  if (c == 'V' || c == 'K') {
    phoneHeard = true;
    lastPhone = replyStart = now;
    replyScheduled = true;
    if (c == 'V' && !stopRequested) {
      heardPermit = true;
      lastPermit = now;
    } else revokePermit();
  } else if (c == 'R') {
    if (!replyScheduled || now - replyStart >= PHONE_REPLY_WINDOW_MS) {
      replyStart = now;
      replyScheduled = true;
    }
    reportAllPhone();
  } else if (c == 'S') {
    requestStart();
  } else if (c == 'I') {
    if (phoneFresh()) frontIrRequested = true;
  } else if (c == 'W') {
    // White-floor measurement was removed; older apps still send W.
    report(REPORT_CAL_SETUP);
  } else if (c == 'Q') {
    beginCalibrationMeasurement();
  } else if (c == 'L' || c == 'Y') {
    if (!needsInitialization() || !permitted() || stopRequested || jobStore.writing || measuringCalibration()) return;
    if (c == 'L') {
      manualHeld = true;
      lastManual = now;
      return;
    }
    manualHeld = false;
    if (!startSamplingReady() || allBlackSamples < 3) {
      reportStartPosition();
      return;
    }
    prepareAtStart();
  } else if ((c >= '1' && c <= '6') || (c >= 'A' && c <= 'F')) {
    if (const __FlashStringHelper *block = startBlock()) {
      reportNotice(block);
      return;
    }
    if (c >= '1' && c <= '6') {
      const uint8_t index = c - '1';
      selectedLoad = index;  // finished cells may run again
    } else {
      const uint8_t index = c - 'A';
      selectedUnload = index;
    }
    report(REPORT_SELECTION);
  }
}
