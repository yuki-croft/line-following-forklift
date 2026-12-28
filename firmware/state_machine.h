#pragma once

// [설명] 상태 머신의 핵심: 현재 상태(state)에 맞는 동작을 switch문으로 한 단계씩 실행합니다.
//        보정 측정 중이거나 EEPROM 저장 중이면(비상 제외) 아무것도 하지 않고 기다립니다.
void tickState() {
  if (measuringCalibration() || (jobStore.writing && state != EMERGENCY)) return;
  if (liftCanFollow() && (state == TRACK || state == ADVANCE || state == TURN_SETTLE || (state == TURN && !timedSpinActive()) ||
                          state == EXIT_ADVANCE)) {
    moveLift();
  }
  switch (state) {
    case INIT: moveManualLift(); break;
    case WAIT: break;
    case TRACK: tickTrack(); break;
    // [설명] 선반 앞에서 포크 높이를 맞추고, 끝나면 접근 거리·적외선 카운터를 초기화하고 APPROACH로.
    case CELL_PREP:
      if (moveLift()) {
        approachMs = 0;
        approachOdometer = odometer;
        pickApproachMs = 0;
        pickApproachExtra = false;
        frontHits = 0;  // count only detections made during the approach
        enter(APPROACH);
      }
      break;
    // [설명] 교차점 중심까지 계산된 거리만큼 직진 → 설정된 추가 전진 시간 → 회전 전 정지(TURN_SETTLE).
    case ADVANCE:
      // A real corner leaves every sensor past the tape end. The centre on black again means the
      // "corner" was a seam gap: cancel and keep tracking.
      if (turnForCorner && lineDataFresh() && black[CENTER]) {
        turnForCorner = false;
        reportNotice(F("CORNER CANCEL"));
        enter(TRACK);
        break;
      }
      // Measured from the start of the advance, so resuming after an emergency does not repeat it.
      if (travelTenths(odometer - advanceOdometer) < motionTarget) {
        wheelLeft = wheelRight = LINE_BASE_SPEED;
      } else if (shelfExtraDrivenMs < (turnForCorner ? CORNER_EXTRA_FORWARD_MS : SHELF_ENTRY_EXTRA_FORWARD_MS)) {
        shelfExtraDriving = true;
        wheelLeft = wheelRight = LINE_BASE_SPEED;
      } else enter(TURN_SETTLE);
      break;
    case TURN_SETTLE:
      if (now - stateMs >= TURN_SETTLE_MS) startTurn();
      break;
    case TURN: tickTurn(); break;
    case APPROACH: tickApproach(); break;
    // [설명] 짐 들기/내리기: 리프트가 목표 높이에 닿으면 칸 상태와 작업 단계를 갱신·저장하고 후진 시작.
    //        &= ~(1 << n): n번 비트 끄기(짐 없음) / |= (1 << n): n번 비트 켜기(짐 있음).
    case PICK:
    case DROP:
      if (moveLift()) {
        cargo = state == PICK ? '1' : '2';
        if (state == PICK) {
          jobStore.record.loadMask &= ~(1 << loadCell);
          jobStore.record.phase = JOB_LOADED;
        } else {
          jobStore.record.unloadMask |= 1 << unloadCell;
          jobStore.record.phase = JOB_UNLOADED;
        }
        jobStore.save();
        report(REPORT_OCCUPANCY);
        startReverse();
      }
      break;
    case REVERSE: tickReverse(); break;
    // [설명] 선반에서 후진해 나온 뒤, 본선 교차점 중심까지 앞으로 조금 전진하고 회전 준비.
    case EXIT_ADVANCE:
      // Wait for the rearward motion to settle before using the forward timing model.
      if (now - stateMs < TURN_SETTLE_MS) break;
      if (travelTenths(odometer - stateOdometer) < motionTarget) wheelLeft = wheelRight = LINE_BASE_SPEED;
      else enter(TURN_SETTLE);
      break;
    case TRAVEL_HEIGHT:
      // [설명] 이동용 포크 높이에 도달하면 나가기 동작을 이어 가거나 라인 추적으로 돌아갑니다.
      if (!moveLift()) break;
      if (exitPending) {
        exitPending = false;
        enter(EXIT_ADVANCE);
      } else enter(TRACK);
      break;
    // [설명] 포크를 내린 뒤 출발선(가로줄) 위인지 확인하고 작업을 마칩니다.
    case PARK:
      if (moveLift()) {
        if (allBlackSamples < 3) {
          engageEmergency('T', STOP_PARK_LINE);
          break;
        }
        finishJobAtStart();
      }
      break;
    case EMERGENCY:
      digitalWrite(PIN_RED_LED, now % 300 < 150 ? HIGH : LOW);
      if (manualRecovery && !stopRequested && !jobStore.writing) moveManualLift();
      break;
  }
}

// [설명] 현재 상태를 앱이 쓰는 한 글자 코드로 바꿉니다(w 대기, l 상차로, a 접근, u 들기, b 후진, m 하차로, r 복귀 등).
char statusCode() {
  switch (state) {
    case INIT: return exitKind == '-' ? 'i' : exitKind;
    case WAIT: return exitKind == '-' ? 'w' : exitKind;
    case EMERGENCY: return 'e';
    case APPROACH: return route == TO_LOAD ? 'a' : 'd';
    case PICK: return 'u';
    case DROP: return 'd';
    case REVERSE: case EXIT_ADVANCE: return 'b';
    case TRAVEL_HEIGHT:
      if (exitPending) return 'b';
      return route == TO_LOAD ? 'l' : route == TO_UNLOAD ? 'm' : 'r';
    case PARK: return exitKind;
    default: return route == TO_LOAD ? 'l' : route == TO_UNLOAD ? 'm' : 'r';
  }
}

// [설명] 비상 정지 후 앱의 재개('G') 또는 복귀('X') 명령을 받아들일 수 있는지 판단합니다(후방 안전 등 확인).
bool allowRecovery(char kind) {
  if (state != EMERGENCY || stopRequested || !permitted() || manualRecovery) return false;
  if (emergencyReason == 'A' && kind == 'G') return false;
  if (emergencyReason == 'R' && !rearClear()) return false;
  if (previousState == REVERSE && !rearClear()) return false;
  if (kind == 'X' && (previousState == APPROACH || previousState == REVERSE) && !rearClear()) return false;
  return kind == 'G' || (jobActive && previousState != PARK);
}

// [설명] G: 멈추기 전 상태로 이어서 진행 / X: 작업을 그만두고 출발점으로 복귀(필요하면 먼저 후진).
void recover(char kind) {
  if (kind == 'G') {
    enter(previousState);
    return;
  }
  returningByRequest = true;
  if (previousState == APPROACH) startReverse();
  else if (previousState == REVERSE) enter(REVERSE);
  else {
    route = RETURN;
    setLiftTarget(0);
    // exitPending keeps an interrupted exit going (lower, advance, spin) before the return.
    enter(exitPending || !liftCanFollow() ? TRAVEL_HEIGHT : TRACK);
  }
}
