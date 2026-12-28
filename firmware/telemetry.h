#pragma once

// [설명] 블루투스로 들어온 글자를 한 바퀴에 최대 32개까지 읽어 FrameReader로 분류한 뒤 처리합니다.
void pollCommands() {
  for (uint8_t i = 0; i < 32 && bt.available(); ++i) {
    const char c = bt.read();
    lastPhoneByte = now;
    switch (input.accept(c, now)) {
      case FrameReader::STOP_PREFIX:
        stopRequested = true;
        heardPermit = false;
        engageEmergency('C');
        report(REPORT_STOP_PENDING);
        break;
      case FrameReader::FRAME: handlePhoneFrame(); break;
      case FrameReader::SINGLE: handlePhoneByte(c); break;
      default: break;
    }
  }
}

// [설명] 연결 상태나 준비 상태가 바뀌면 보고하고, 1초마다 연결·라인 센서 값을 정기 보고합니다.
void servicePhone() {
  const bool connected = phoneFresh();
  const bool ready = startBlock() == nullptr;
  if (connected != linkWasFresh) {
    linkWasFresh = connected;
    reportAllPhone();
  }
  if (ready != readyWas) {
    readyWas = ready;
    report(REPORT_READY);
  }
  if (now - lastLinkReport >= LINK_REPORT_MS) {
    lastLinkReport = now;
    report(REPORT_LINK);
    report(REPORT_READY);
    if (stopRequested) report(REPORT_STOP_PENDING);
  }
  if (connected && now - lastLineReport >= LINE_REPORT_MS) {
    lastLineReport = now;
    report(REPORT_LINE);
  }
  if (lineNotice) {
    lineNotice = false;
    reportNotice(F("LINE LOST"));
  }
}

// [설명] 현재 진행 상태를 'ST TO LOAD' 같은 문구로 만듭니다.
static void makePhoneStatus() {
  if (lineRecovering) return;
  switch (statusCode()) {
    case 'w': strcpy_P(phoneLine, PSTR("ST WAIT")); break;
    case 'l': strcpy_P(phoneLine, PSTR("ST TO LOAD")); break;
    case 'a': strcpy_P(phoneLine, PSTR("ST APPROACH")); break;
    case 'u': strcpy_P(phoneLine, PSTR("ST LIFT UP")); break;
    case 'b': strcpy_P(phoneLine, PSTR("ST REVERSE")); break;
    case 'm': strcpy_P(phoneLine, PSTR("ST TO UNLOAD")); break;
    case 'd': strcpy_P(phoneLine, PSTR("ST UNLOAD")); break;
    case 'r': strcpy_P(phoneLine, PSTR("ST RETURN")); break;
    case 'c': if ((state == WAIT || state == INIT) && !jobStore.writing) strcpy_P(phoneLine, PSTR("ST DONE")); break;
    case 'x': if ((state == WAIT || state == INIT) && !jobStore.writing) strcpy_P(phoneLine, PSTR("ST RETURNED")); break;
  }
}

// [설명] 보고 종류별로 앱에 보낼 한 줄 문자열(phoneLine)을 만듭니다. 보낼 내용이 없으면 빈 문자열로 둡니다.
static void makePhoneReport(uint8_t kind) {
  const JobRecord &record = jobStore.record;
  phoneLine[0] = '\0';
  switch (kind) {
    case REPORT_ACK:
      strcpy(phoneLine, actionReply);
      actionIsStop = false;
      break;
    case REPORT_EMERGENCY:
      if (state != EMERGENCY) strcpy_P(phoneLine, PSTR("EM CLEAR"));
      else {
        strcpy_P(phoneLine, PSTR("EMERGENCY C 00"));
        phoneLine[10] = emergencyReason;
        writeHex(phoneLine + 12, emergencyId, 2);
      }
      break;
    case REPORT_STOP_PENDING:
      if (stopRequested) strcpy_P(phoneLine, PSTR("STOP PENDING"));
      break;
    case REPORT_STOP_CAUSE:
      if (state == EMERGENCY) {
        strcpy_P(phoneLine, PSTR("STOP WHY 00 00"));
        writeHex(phoneLine + 9, emergencyId, 2);
        writeHex(phoneLine + 12, emergencyCause, 2);
      }
      break;
    case REPORT_LINK:
      strcpy_P(phoneLine, phoneFresh() ? PSTR("LINK OK") : PSTR("LINK LOST"));
      break;
    case REPORT_LINK_DETAIL:
      if (!phoneFresh()) strcpy_P(phoneLine, PSTR("LINK PHONE LOST"));
      break;
    case REPORT_CAL_SETUP:
      switch (calibrationSetup) {
        case CAL_NEED_LINE: strcpy_P(phoneLine, PSTR("CAL SETUP LINE")); break;
        case CAL_READ_LINE: strcpy_P(phoneLine, PSTR("CAL SETUP READING B")); break;
        case CAL_READY: strcpy_P(phoneLine, PSTR("CAL SETUP READY")); break;
      }
      break;
    case REPORT_RECOVERY:
      if (jobStore.fault) strcpy_P(phoneLine, PSTR("STORAGE ERROR"));
      else if (!jobStore.writing) {
        if (requiresCheck) {
          strcpy_P(phoneLine, PSTR("CHECK 0000 1A"));
          writeHex(phoneLine + 6, record.id, 4);
          phoneLine[11] = '1' + record.load;
          phoneLine[12] = 'A' + record.unload;
        } else strcpy_P(phoneLine, PSTR("CHECK CLEAR"));
      }
      break;
    case REPORT_OCCUPANCY:
      if (jobStore.writing) break;
      strcpy_P(phoneLine, PSTR("OCC 000000 000000"));
      for (uint8_t i = 0; i < 6; ++i) {
        phoneLine[4 + i] = jobStore.fault || (requiresCheck && i == record.load) ?
          '?' : record.loadMask & (1 << i) ? '1' : '0';
        phoneLine[11 + i] = jobStore.fault || (requiresCheck && i == record.unload) ?
          '?' : record.unloadMask & (1 << i) ? '1' : '0';
      }
      break;
    case REPORT_JOB:
      if (jobStore.writing) break;
      if (record.phase == JOB_IDLE) strcpy_P(phoneLine, PSTR("JOB NONE"));
      else {
        strcpy_P(phoneLine, PSTR("JOB 1>A"));
        phoneLine[4] = '1' + record.load;
        phoneLine[6] = 'A' + record.unload;
      }
      break;
    case REPORT_SELECTION:
      strcpy_P(phoneLine, PSTR("SELECT --"));
      if (selectedLoad != NO_CELL) phoneLine[7] = '1' + selectedLoad;
      if (selectedUnload != NO_CELL) phoneLine[8] = 'A' + selectedUnload;
      break;
    case REPORT_READY:
      if (needsInitialization()) strcpy_P(phoneLine, PSTR("NEED INIT"));
      else strcpy_P(phoneLine, startBlock() ? PSTR("NOT READY") : PSTR("READY"));
      break;
    case REPORT_START_CHECK:
      strcpy_P(phoneLine, PSTR("START CHECK L"));
      break;
    case REPORT_START_CHECK_RIGHT:
      strcpy_P(phoneLine, PSTR("START CHECK R"));
      break;
    case REPORT_START_SEEN:
      if (startSeenMask == (TRACK_LEFT | TRACK_RIGHT)) strcpy_P(phoneLine, PSTR("START LR SEEN"));
      else {
        strcpy_P(phoneLine, PSTR("START C SEEN"));
        if (!(startSeenMask & TRACK_CENTER)) phoneLine[6] = startSeenMask & TRACK_LEFT ? 'L' : 'R';
      }
      break;
    case REPORT_START_RESULT:
      if (startResult) strcpy_P(phoneLine, reinterpret_cast<PGM_P>(startResult));
      break;
    case REPORT_NOTICE:
      if (notice) strcpy_P(phoneLine, reinterpret_cast<PGM_P>(notice));
      break;
    case REPORT_POSITION:
      snprintf_P(phoneLine, sizeof(phoneLine), PSTR("POS %04u/%04u/%04u %u%c"),
                 rejectedLine[LEFT], rejectedLine[CENTER], rejectedLine[RIGHT],
                 static_cast<unsigned>(rejectedCount), rejectedReason);
      break;
    case REPORT_ZONE:
      if (jobActive && state != EMERGENCY && !lineRecovering) {
        strcpy_P(phoneLine, PSTR("ZONE 0"));
        phoneLine[5] = '0' + segment;
      }
      break;
    case REPORT_STATUS:
      makePhoneStatus();
      break;
    case REPORT_CALIBRATION:
      if (jobActive && runCalibration.active && calibrationReportIndex < 3) {
        uint8_t sensor = calibrationReportIndex++;
        strcpy_P(phoneLine, PSTR("CAL L ---000"));
        phoneLine[4] = "LCR"[sensor];
        writeHex(phoneLine + 9, runCalibration.black[sensor], 3);
        if (calibrationReportIndex < 3) report(REPORT_CALIBRATION);
      }
      break;
    case REPORT_LINE:
      if (lineDataFresh()) {
        snprintf_P(phoneLine, sizeof(phoneLine), PSTR("LINE %04u/%04u/%04u"),
                   static_cast<unsigned>(lineValue[LEFT]), static_cast<unsigned>(lineValue[CENTER]),
                   static_cast<unsigned>(lineValue[RIGHT]));
      }
      break;
    case REPORT_FRONT_IR:
      strcpy_P(phoneLine, PSTR("IR -"));
      phoneLine[3] = frontIrReport;
      break;
  }
}

// [설명] 블루투스 송신이 서보 펄스를 망가뜨리지 않는 순간인지 확인합니다.
//          NeoSWSerial은 1글자 보내는 약 1ms 동안 인터럽트를 막는데, Servo 라이브러리는 Timer1 인터럽트로 펄스를 만듭니다.
//          그래서 서보 핀이 모두 LOW이고 다음 Timer1 이벤트까지 충분히 남았을 때만 송신합니다(바퀴 떨림 방지).
//          PINB/OCR1A/TCNT1/TIMSK1/TIFR1은 ATmega328P의 하드웨어 레지스터를 직접 읽는 것입니다.
static bool servoRefreshAllowsTransmit() {
  // D10-D12 are on PORTB of the UNO. Protect both the current servo pulses
  // and the next Timer1 event while NeoSWSerial masks interrupts for a byte.
  const uint8_t servoPins = digitalPinToBitMask(PIN_SERVO_LEFT) |
                            digitalPinToBitMask(PIN_SERVO_RIGHT) |
                            digitalPinToBitMask(PIN_SERVO_LIFT);
  constexpr uint16_t ticksPerUs = F_CPU / 8000000UL;
  constexpr uint16_t transmitGuardTicks = 1250 * ticksPerUs;
  bool canTransmit;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    const uint16_t nextCompare = OCR1A;
    const uint16_t timer = TCNT1;
    canTransmit = !(PINB & servoPins) && (TIMSK1 & _BV(OCIE1A)) &&
                  nextCompare > timer && nextCompare - timer >= transmitGuardTicks &&
                  !(TIFR1 & _BV(OCF1A));
  }
  return canTransmit;
}

// [설명] 보낼 목록에서 보고 하나를 꺼내 줄 끝에 '\n'을 붙이고, loop마다 1글자씩 보냅니다.
//        응답 창 밖이거나, 수신 중이거나, 적외선 측정 중이거나, 서보 타이밍이 위험하면 이번 바퀴는 보내지 않습니다.
void tickOutput() {
  if (!replyScheduled || now - replyStart >= PHONE_REPLY_WINDOW_MS ||
      now - lastPhoneByte < PHONE_RX_QUIET_MS || now - lastTx < 2 || irPending ||
      bt.available() || !servoRefreshAllowsTransmit()) return;
  if (phoneIndex == phoneLength) {
    for (uint8_t kind = 0; kind < REPORT_COUNT; ++kind) {
      const uint32_t mask = uint32_t(1) << kind;
      if (!(pendingReports & mask)) continue;
      pendingReports &= ~mask;
      makePhoneReport(kind);
      if (phoneLine[0] == '\0') continue;
      phoneLength = strlen(phoneLine);
      phoneLine[phoneLength++] = '\n';
      phoneIndex = 0;
      break;
    }
    if (phoneIndex == phoneLength) return;
  }
  if (bt.write(phoneLine[phoneIndex]) == 1) {
    ++phoneIndex;
    lastTx = now;
  }
}
