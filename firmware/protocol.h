#pragma once

// ================================================================================================
// Protocol
// ================================================================================================
// [설명] 수업 자료에 없는 부분의 설명 주석은 '// [설명]'으로 시작합니다.
//        폰(앱) ↔ 센터 보드 ↔ 지게차 사이의 블루투스 통신 규칙(프로토콜)을 정의하는 파일입니다.

// [설명] PERMIT(주행 허가): 앱이 'V' 신호를 주기적으로 보내야 지게차가 움직입니다.
//        600ms 동안 허가 신호가 없으면 통신이 끊긴 것으로 보고 멈춥니다(안전장치, 데드맨 스위치와 비슷).
constexpr unsigned long PERMIT_INTERVAL_MS = 200;
constexpr unsigned long PERMIT_TIMEOUT_MS = 600;
constexpr unsigned long STATUS_INTERVAL_MS = 500;
constexpr unsigned long STATUS_TIMEOUT_MS = 1500;

// [설명] 0~15 숫자를 16진수 문자('0'~'F') 하나로 바꿉니다. 통신 메시지에 번호를 짧게 넣기 위해 사용.
constexpr char hexDigit(uint8_t value) {
  return "0123456789ABCDEF"[value & 15];
}

// [설명] 숫자를 지정한 자릿수의 16진수 문자열로 text에 써 넣습니다(뒤 자리부터 4비트씩).
inline void writeHex(char *text, uint16_t value, uint8_t digits) {
  while (digits != 0) {
    text[--digits] = hexDigit(value);
    value >>= 4;
  }
}

// [설명] 16진수 문자열을 숫자로 바꿉니다. 잘못된 문자가 있으면 false를 돌려줍니다.
inline bool readHex(const char *text, uint8_t digits, uint16_t &value) {
  value = 0;
  for (uint8_t i = 0; i < digits; ++i) {
    char c = text[i];
    if (c >= '0' && c <= '9') value = (value << 4) | (c - '0');
    else if (c >= 'A' && c <= 'F') value = (value << 4) | (c - 'A' + 10);
    else return false;
  }
  return true;
}

// [설명] FrameReader: 블루투스로 1바이트씩 들어오는 문자를 모아 메시지(프레임)를 만드는 구조체.
//          '@'로 시작해서 줄바꿈('\n')으로 끝나는 것이 여러 글자짜리 명령(FRAME),
//          '@' 없이 온 글자는 한 글자 명령(SINGLE)입니다.
//          '@H'(정지 명령)는 끝까지 기다리지 않고 첫 글자에서 바로 알립니다(STOP_PREFIX) → 빠른 비상 정지.
//          글자 사이가 40ms 이상 끊기면 읽던 프레임을 버립니다.
struct FrameReader {
  // [설명] enum: 이름 붙인 정수 상수 묶음. 결과 종류를 숫자 대신 이름으로 다룹니다.
  enum Result { NONE, SINGLE, FRAME, STOP_PREFIX };
  static constexpr unsigned long GAP_TIMEOUT_MS = 40;
  char data[12];
  uint8_t length = 0;
  bool reading = false;
  bool overflow = false;
  unsigned long lastByte = 0;

  // [설명] 새 글자 c를 받아 처리하고, 그 결과(NONE/SINGLE/FRAME/STOP_PREFIX)를 돌려줍니다.
  Result accept(char c, unsigned long now, unsigned long gapTimeoutMs = GAP_TIMEOUT_MS) {
    if (reading && now - lastByte >= gapTimeoutMs) reading = false;
    lastByte = now;
    if (c == '@') {
      reading = true;
      overflow = false;
      length = 0;
      return NONE;
    }
    if (!reading) return SINGLE;
    if (c == '\n') {
      reading = false;
      return !overflow && length != 0 ? FRAME : NONE;
    }
    if (length == sizeof(data)) overflow = true;
    else data[length++] = c;
    return length == 1 && c == 'H' ? STOP_PREFIX : NONE;
  }
};
