#pragma once

// ================================================================================================
// RunCalibration
// ================================================================================================
// [설명] 수업 자료에 없는 부분의 설명 주석은 '// [설명]'으로 시작합니다.
//        출발선(검은 가로줄) 위에 멈춘 상태에서 라인 센서 3개의 '검정' 값을 측정하는 보정 기능입니다.

// Stationary start-line measurement (trimmed mean of SAMPLE_COUNT samples per sensor).
// [설명] 센서마다 12번 측정해 저장한 뒤, 가장 작은 값과 가장 큰 값을 버리고 평균을 냅니다(절사 평균).
//        튀는 값 하나가 결과를 망치지 않게 하는 방법입니다.
struct RunCalibration {
  static constexpr uint8_t SAMPLE_COUNT = 12;
  // [설명] analogRead 값이 이 이상이면 '검정'으로 판단하는 기준값(이 코드 전체에서 공통으로 사용).
  static constexpr uint16_t BLACK_MIN = 100;
  uint16_t samples[3][SAMPLE_COUNT];
  uint16_t black[3];
  uint8_t count = 0;
  bool active = false;

  void reset() {
    clearSamples();
    active = false;
  }

  void clearSamples() {
    count = 0;
  }

  // [설명] 센서 3개의 현재 값을 한 번 기록합니다(12개가 차면 더 받지 않음).
  void add(const int *raw) {
    if (count == SAMPLE_COUNT) return;
    for (uint8_t i = 0; i < 3; ++i) samples[i][count] = raw[i];
    ++count;
  }

  // [설명] 삽입 정렬: 한 센서의 측정값을 작은 값부터 순서대로 정렬합니다.
  void sortChannel(uint8_t sensor) {
    uint16_t *values = samples[sensor];
    for (uint8_t i = 1; i < count; ++i) {
      uint16_t value = values[i];
      uint8_t j = i;
      while (j != 0 && value < values[j - 1]) {
        values[j] = values[j - 1];
        --j;
      }
      values[j] = value;
    }
  }

  // [설명] 12개가 다 모이면 센서별 절사 평균을 구하고, 셋 다 검정 기준 이상이어야 성공(출발선 위에 바르게 놓임).
  bool measureStartLine() {
    if (count != SAMPLE_COUNT) return false;
    for (uint8_t i = 0; i < 3; ++i) {
      black[i] = trimmedMean(i);
      if (black[i] < BLACK_MIN) return false;
    }
    return true;
  }

 private:
  // [설명] 정렬 후 맨 앞(최솟값)과 맨 뒤(최댓값)를 빼고 나머지의 평균을 구합니다.
  uint16_t trimmedMean(uint8_t sensor) {
    sortChannel(sensor);
    uint16_t sum = 0;
    for (uint8_t i = 1; i < count - 1; ++i) sum += samples[sensor][i];
    return sum / (count - 2);
  }
};
