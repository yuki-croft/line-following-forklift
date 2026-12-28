# 라인 트레이싱 자동 지게차

[![작동 영상과 구현 원리](docs/open.svg)](https://yuki-croft.github.io/line-following-forklift/)

이 지게차는 검은 선을 따라가며 지정된 선반에서 화물을 들어 올리고, 반대편 선반에 내려놓은 뒤 출발점으로 돌아옵니다. 상차와 하차 위치를 고르면 차체에 탑재한 Arduino UNO가 분기 판단부터 포크 조작까지 수행합니다.

**[전체 운반 과정 보기](media/forklift.mp4)** · [MP4 다운로드](https://raw.githubusercontent.com/yuki-croft/line-following-forklift/main/media/forklift.mp4) · [기구와 주행 원리](docs/operation.md) · [펌웨어 빌드](docs/build-and-test.md)

실제 모형의 주행을 2배속으로 편집한 60초 무음 영상입니다.

| 00:11 상차 | 00:26 운반 | 00:46 하차 |
| :---: | :---: | :---: |
| ![왼쪽 선반에 포크를 넣는 지게차](media/pickup.jpg) | ![검은 본선을 따라가는 지게차](media/transit.jpg) | ![오른쪽 선반으로 진입한 지게차](media/delivery.jpg) |

## 지게차는 어떻게 화물을 옮기나요?

1. **선반을 찾습니다.** 3채널 라인 센서로 폭 38 mm의 테이프를 따라갑니다. 모서리와 분기를 구별해 상차 구역과 하차 구역에서 각각 3개 분기, 2개 층으로 구성된 6칸 중 목적지를 찾습니다.
2. **포크 높이를 맞춥니다.** 서보 모터와 주사기 실린더로 포크를 움직입니다. 리프트가 움직인 시간을 누적해 높이를 추정하고 전방 적외선 센서가 선반을 네 번 연속 감지하면 접근을 마칩니다.
3. **화물을 들고 후진합니다.** 라인 센서가 차축보다 35 mm 앞에 있어 후진할 때는 차축이 센서보다 먼저 움직입니다. 후진 전용 조향으로 차축을 선 쪽으로 유도하고 초음파 센서로 뒤쪽 장애물을 확인합니다.
4. **하차 후 복귀합니다.** 반대편 선반에 화물을 내려놓고 본선으로 나옵니다. 출발 표식을 인식하면 정차하고 포크를 내립니다.

## 차체와 펌웨어

| 동작 | 구현 |
| --- | --- |
| 센서 측정과 모터 출력 | [메인 루프](firmware/firmware.ino) · [센서](firmware/sensors.h) · [구동 제어](firmware/control.h) |
| 분기 판별과 회전 | [라인 추적](firmware/line_tracking.h) · [경로 판단](firmware/route_tracking.h) · [회전](firmware/turns.h) |
| 선반 접근과 후진 | [선반 동작](firmware/shelf.h) · [상태 전이](firmware/state_machine.h) |
| 중단된 작업 복구 | [EEPROM 기록](firmware/job_store.h) · [작업 관리](firmware/jobs.h) |

[하드웨어 연결과 제어 설계](docs/architecture.md)에서 핀 배치, 센서 오인식 처리, 후진 조향과 작업 복구 과정을 설명합니다.

## 작업 지시와 상태 확인

[Windows 조종기](Controller)는 Bluetooth로 상·하차 칸을 전달하고 지게차의 상태를 표시합니다. 주행 허가를 200 ms마다 보내며 지게차는 600 ms 동안 허가를 받지 못하면 주행 출력을 차단합니다. 전원이 끊겼을 때 화물 위치가 불확실하면 다음 작업 전에 작업자에게 확인을 요청합니다.

## 검증 범위

- Arduino UNO에서 펌웨어를 빌드한 결과 플래시 26,488 B와 전역 변수용 RAM 817 B를 사용했습니다.
- 실제 모형의 운반 과정은 위 영상에서 확인할 수 있습니다. 리프트 높이와 이동 거리는 구동 시간으로 추정하므로 하중과 노면에 따라 오차가 발생할 수 있습니다.
- [가상 지게차 통합 시험](Controller/Tests/Program.cs)에서는 PC 조종기의 정상 작업, 통신 중단, 정지 재시도와 복구 등 62개 검사를 두 차례 통과했습니다. 이 검사는 실물의 제동 거리나 운반 성공률을 측정하지 않습니다.

이 프로젝트는 ABOT 차체를 사용한 교육용 팀 프로젝트입니다. [빌드와 시험 방법](docs/build-and-test.md)과 [설계 결정](docs/design-decisions.md)을 참고하세요.

## 사용 도구

[Arduino](https://docs.arduino.cc/language-reference/), [Servo](https://github.com/arduino-libraries/Servo), EEPROM, [NeoSWSerial](https://github.com/SlashDevin/NeoSWSerial), C# WinForms를 사용했습니다. 코드와 주석 작성에는 Claude를, 구조 정리와 시험 보완에는 Codex를 활용했습니다.
