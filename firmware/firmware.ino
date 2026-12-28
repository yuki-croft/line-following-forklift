#include <Arduino.h>
#include <Servo.h>
#include <NeoSWSerial.h>
#include <EEPROM.h>
#include <avr/eeprom.h>
#include <util/atomic.h>
#include <stdint.h>

// Include in dependency order to preserve one translation unit.
#include "config.h"
#include "declarations.h"
#include "protocol.h"
#include "job_store.h"
#include "run_calibration.h"
#include "control.h"
#include "sensors.h"
#include "line_tracking.h"
#include "calibration.h"
#include "jobs.h"
#include "state_machine.h"
#include "route_tracking.h"
#include "departure.h"
#include "pivot.h"
#include "turns.h"
#include "shelf.h"
#include "commands.h"
#include "telemetry.h"

// [설명] 지난 loop()가 돈 시각(ms). millis()와 비교해 한 바퀴에 걸린 시간(elapsed)을 구합니다.
static unsigned long lastTick = 0;

void setup() {
  pinMode(PIN_IR_TX, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_US_TRIG, OUTPUT);
  pinMode(PIN_US_ECHO, INPUT);
  pinMode(PIN_RED_LED, OUTPUT);
  pinMode(PIN_FRONT_IR_RX, INPUT);
  // [설명] attach() 전에 정지 펄스를 먼저 정해 두면, 연결 순간 서보가 튀어 움직이는 것을 막을 수 있습니다.
  leftServo.writeMicroseconds(LEFT_WHEEL_NEUTRAL_US);
  rightServo.writeMicroseconds(RIGHT_WHEEL_NEUTRAL_US);
  liftServo.writeMicroseconds(SERVO_STOP_US);
  leftServo.attach(PIN_SERVO_LEFT);
  rightServo.attach(PIN_SERVO_RIGHT);
  liftServo.attach(PIN_SERVO_LIFT);
  // [설명] 블루투스 소프트웨어 시리얼을 9600bps로 시작합니다(모듈에 설정된 속도와 같아야 함).
  bt.begin(9600);
  // [설명] EEPROM에서 마지막 작업 기록을 읽어 옵니다. 전원이 꺼졌을 때 하던 일이 무엇인지 복원합니다.
  jobStore.load();
  // [설명] 진행 중인 작업이 없으면 상차 칸 6개는 모두 '짐 있음', 하차 칸 6개는 모두 '비어 있음'으로 둡니다.
  //        CELL_MASK(0x3F) = 2진수 111111, 칸 하나당 비트 하나(비트마스크).
  if (jobStore.record.phase == JOB_IDLE) {
    jobStore.record.loadMask = CELL_MASK;  // no job: every cell available
    jobStore.record.unloadMask = 0;
  }
  // [설명] 예전 버전이 남긴 '보정 중' 기록이면 나중에 지우도록 표시합니다.
  discardLegacyCalibration = jobStore.record.phase == JOB_CALIBRATING;
  // [설명] 작업 도중 꺼졌다 켜졌다면 포크 위/선반의 짐 상태를 사람이 확인해야 하는지 판단합니다.
  requiresCheck = !jobStore.fault && jobNeedsCargoCheck();
  // [설명] 현재 상태 전부를 폰(앱)으로 보낼 목록에 올립니다. 실제 전송은 loop()의 tickOutput()에서 조금씩 합니다.
  reportAllPhone();
}

// [설명] loop()는 delay() 없이 매우 빠르게 반복됩니다(비차단 방식). 각 함수는 '지금 할 일'만 조금 하고 바로 돌아오므로
//        주행·센서·블루투스·안전 검사가 동시에 돌아가는 것처럼 동작합니다. 순서:
//          시간 계산 → 이동 거리 누적 → 출력 초기화 → 폰 명령 읽기 → 라인 센서 → 안전 검사 → EEPROM 저장 진행
//          → 전방 적외선 → 후방 센서 → 안전 검사 → 보정 진행 → 상태 머신 → 모터 출력 → 폰 보고 갱신 → 폰 전송
void loop() {
  now = millis();
  elapsed = now - lastTick;
  lastTick = now;
  // [설명] 지난 바퀴 동안 바퀴에 준 속도 × 시간으로 이동 거리(추정 주행계)를 쌓습니다.
  accountMotion();
  // [설명] 매 바퀴 바퀴/리프트 명령을 0(정지)에서 시작합니다. 아래 상태 함수가 값을 넣지 않으면 그대로 멈춥니다.
  wheelLeft = wheelRight = 0;
  liftDrive = 0;
  pollCommands();
  sampleLines();
  checkSafety();
  tickJobStore();
  sampleFrontIr();
  if (!irPending) sampleRear();
  checkSafety();
  tickCalibrationSetup();
  tickState();
  applyOutputs();
  servicePhone();
  tickOutput();
}
