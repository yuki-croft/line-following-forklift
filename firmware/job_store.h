#pragma once

// ================================================================================================
// JobStore
// ================================================================================================
// [설명] 수업 자료에 없는 부분의 설명 주석은 '// [설명]'으로 시작합니다.
//        작업 기록을 EEPROM(전원이 꺼져도 지워지지 않는 메모리)에 안전하게 저장/복원하는 파일입니다.
//        저장 칸 2개를 번갈아 쓰는 방식이라, 쓰는 도중 전원이 꺼져도 직전의 완전한 기록 하나는 남습니다.

// [설명] EEPROM.h: 아두이노 EEPROM 읽기/쓰기 라이브러리. avr/eeprom.h: 쓰기 준비 여부(eeprom_is_ready) 확인용.

// [설명] 선택된 칸이 없음을 뜻하는 값. CELL_MASK는 칸 6개 전부를 뜻하는 비트마스크(111111).
constexpr uint8_t NO_CELL = 0xFF;
constexpr uint8_t CELL_MASK = 0x3F;

// [설명] 작업 단계: 없음 / 출발함 / 짐 드는 중 / 짐 실음 / 내리는 중 / 내림 / (예전)보정 중 / 알 수 없음.
enum JobPhase : uint8_t {
  JOB_IDLE, JOB_ACTIVE, JOB_PICKING, JOB_LOADED, JOB_DROPPING, JOB_UNLOADED, JOB_CALIBRATING, JOB_UNKNOWN
};

// [설명] EEPROM에 저장하는 작업 기록 한 건.
//          generation: 저장할 때마다 1씩 늘어 두 칸 중 어느 쪽이 최신인지 구분 / id: 작업 번호
//          loadMask·unloadMask: 칸별 짐 유무 비트 / load·unload: 이번 작업의 칸 번호 / phase: 진행 단계
struct JobRecord {
  uint16_t generation = 0;
  uint16_t id = 0;
  uint8_t loadMask = CELL_MASK;
  uint8_t unloadMask = 0;
  uint8_t load = NO_CELL;
  uint8_t unload = NO_CELL;
  JobPhase phase = JOB_IDLE;
};

// [설명] class: 데이터(record 등)와 기능(load/save/tick)을 하나로 묶은 것.
class JobStore {
 public:
  JobRecord record;
  bool fault = false;
  bool writing = false;

  // [설명] 전원이 켜질 때 EEPROM에서 기록을 읽습니다. 현재 형식(버전 2)이 없으면 예전 형식(버전 1)도 확인하고,
  //        둘 다 깨져 있으면 fault(저장소 오류)를 켭니다. EEPROM이 비어 있으면 새 기록을 저장합니다.
  void load() {
    if (loadPair(BASE, SIZE, VERSION)) return;
    // Until the first commit, the opposite slot is untouched and legacy data is still authoritative.
    const bool interruptedFirstWrite = blank(BASE, SIZE) && EEPROM.read(BASE + SIZE) == 0;
    fault = !blank(BASE, 2 * SIZE) && !interruptedFirstWrite;
    if (fault) return;
    if (!loadPair(0, 11, 1) && !blank(0, 22)) {
      fault = true;
      return;
    }
    save();
  }

  // [설명] 저장할 내용을 12바이트 data 배열로 만들고 '쓰기 시작'만 표시합니다. 실제 쓰기는 tick()에서 진행.
  //        data[11]은 체크섬(오류 검사값)으로, 읽을 때 내용이 손상됐는지 확인합니다.
  void save() {
    ++record.generation;
    step = 0;
    data[0] = COMMITTED;
    data[1] = VERSION;
    data[2] = record.generation >> 8;
    data[3] = record.generation;
    data[4] = record.id >> 8;
    data[5] = record.id;
    data[6] = record.loadMask;
    data[7] = record.unloadMask;
    data[8] = record.load;
    data[9] = record.unload;
    data[10] = record.phase;
    data[11] = checksum(data, SIZE);
    writing = true;
  }

  // [설명] loop()에서 매번 불려 EEPROM에 1바이트씩만 씁니다. 한 번에 다 쓰면 수십 ms가 걸려 주행이 멈추기 때문입니다.
  //          순서: 대상 칸의 표시 바이트를 0(미완성)으로 → 내용 기록 → 표시 바이트를 COMMITTED(0xA5, 완성)로 → 칸 전환
  //          EEPROM.update()는 값이 같으면 쓰지 않아 EEPROM 수명을 아낍니다.
  void tick() {
    if (!writing || !eeprom_is_ready()) return;
    const uint8_t target = slot ^ 1;
    const uint8_t address = BASE + target * SIZE;
    if (step == 0) EEPROM.update(address, 0);
    else if (step < SIZE) EEPROM.update(address + step, data[step]);
    else if (step == SIZE) EEPROM.update(address, COMMITTED);
    else {
      slot = target;
      writing = false;
      return;
    }
    ++step;
  }

 private:
  // [설명] BASE: EEPROM 시작 주소 / SIZE: 기록 한 칸 크기 / VERSION: 저장 형식 버전 / COMMITTED: '완성된 기록' 표시값.
  static constexpr uint8_t BASE = 32, SIZE = 12, VERSION = 2, COMMITTED = 0xA5;
  uint8_t slot = 0, step = 0;
  uint8_t data[SIZE];

  // [설명] 해당 구간이 한 번도 쓰이지 않았는지(전부 0xFF인지) 검사합니다.
  static bool blank(uint8_t address, uint8_t length) {
    for (uint8_t i = 0; i < length; ++i) if (EEPROM.read(address + i) != 0xFF) return false;
    return true;
  }

  // [설명] CRC-8 체크섬 계산: 바이트들을 섞어 1바이트 검사값을 만듭니다. 한 비트만 바뀌어도 값이 달라져 손상을 찾아냅니다.
  static uint8_t checksum(const uint8_t *bytes, uint8_t size) {
    uint8_t value = 0;
    for (uint8_t i = 1; i < size - 1; ++i) {
      value ^= bytes[i];
      for (uint8_t bit = 0; bit < 8; ++bit) value = (value & 0x80) ? (value << 1) ^ 0x07 : value << 1;
    }
    return value;
  }

  // [설명] 한 칸을 읽어 표시값·버전·체크섬·값 범위를 모두 검사하고, 정상일 때만 target에 채웁니다.
  static bool read(uint8_t address, uint8_t size, uint8_t version, JobRecord &target) {
    uint8_t bytes[SIZE];
    for (uint8_t i = 0; i < size; ++i) bytes[i] = EEPROM.read(address + i);
    if (bytes[0] != COMMITTED || bytes[1] != version || bytes[size - 1] != checksum(bytes, size)) return false;
    if (bytes[6] > CELL_MASK || bytes[7] > CELL_MASK) return false;
    const bool idle = bytes[8] == NO_CELL && bytes[9] == NO_CELL;
    if (!idle && (bytes[8] >= 6 || bytes[9] >= 6 || (bytes[4] == 0 && bytes[5] == 0))) return false;
    // Version 1 recorded an active job without recording which transfer had happened.
    const uint8_t phase = version == 1 ? (idle ? JOB_IDLE : JOB_UNKNOWN) : bytes[10];
    if (phase > JOB_UNKNOWN || (phase == JOB_IDLE) != idle) return false;
    target.generation = (uint16_t(bytes[2]) << 8) | bytes[3];
    target.id = (uint16_t(bytes[4]) << 8) | bytes[5];
    target.loadMask = bytes[6];
    target.unloadMask = bytes[7];
    target.load = bytes[8];
    target.unload = bytes[9];
    target.phase = static_cast<JobPhase>(phase);
    return true;
  }

  // [설명] 두 칸을 모두 읽어 정상인 것 중 generation이 더 큰(최신) 기록을 고릅니다.
  bool loadPair(uint8_t base, uint8_t size, uint8_t version) {
    JobRecord first, second;
    const bool hasFirst = read(base, size, version, first);
    const bool hasSecond = read(base + size, size, version, second);
    if (!hasFirst && !hasSecond) return false;
    const bool useSecond = hasSecond && (!hasFirst || static_cast<int16_t>(second.generation - first.generation) > 0);
    record = useSecond ? second : first;
    slot = version == VERSION && useSecond ? 1 : 0;
    return true;
  }
};
