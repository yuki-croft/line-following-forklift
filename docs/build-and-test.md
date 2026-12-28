# 실행 및 검증

[프로젝트 개요](../README.md) · [하드웨어 연결 기준](architecture.md#하드웨어-연결-기준)

## Arduino UNO 컴파일

검증 환경은 Arduino CLI 1.6.1, Arduino AVR Boards 1.8.8, Servo 1.3.0, NeoSWSerial 3.0.5입니다. EEPROM은 AVR 코어에 포함됩니다. Arduino CLI가 설치된 별도 개발 환경에서 다음과 같이 컴파일합니다.

```powershell
arduino-cli core update-index
arduino-cli core install arduino:avr@1.8.8
arduino-cli lib install Servo@1.3.0 NeoSWSerial@3.0.5
arduino-cli compile --fqbn arduino:avr:uno firmware
```

저장소 루트에서 실행합니다. Arduino IDE에서는 [firmware.ino](../firmware/firmware.ino)를 열고 Arduino Uno를 선택한 뒤 검증합니다. 업로드와 실물 구동은 이 절차에 포함되지 않습니다.

## Windows 자동 시험

저장소 루트에서 PowerShell을 엽니다. 빌드 스크립트는 Windows의 .NET Framework 4.x 컴파일러를 찾습니다. 별도의 패키지 복원은 없습니다.

```powershell
.\Controller\build.bat
if ($LASTEXITCODE -ne 0) { throw "PC 빌드 실패" }
.\Controller\Tests\ForkliftPcTest.exe
if ($LASTEXITCODE -ne 0) { throw "모의 통합 시험 실패" }
```

예상 결과는 **통과 62 · 실패 0**입니다. 자동 시험은 127.0.0.1의 TCP 5601번 포트를 사용하므로 동시에 여러 번 실행하면 충돌할 수 있습니다. 실제 장치 연결은 필요 없습니다.

| 시나리오 | 관찰할 결과 |
| --- | --- |
| 초기화 → 2번 상차 → B칸 하차 | 선택 응답 후 시작 가능, 운반 완료 후 WAIT |
| 비상 정지 후 0.5초만 재개 버튼 누름 | 재개 프레임을 보내지 않음 |
| 화면 갱신 중단 | 가상 장치가 K를 받고 통신 중단 상태로 전환 |
| 정지 응답 유실 | 네 번 전송 후 허가 보류, 수동 재시도 가능 |
| 작업 기록 복구 | 화물 확인 응답 후 점유 정보 갱신 |
| 잘못된 포트 | 아래 명령에서 안내 문구와 종료 코드 2 반환 |

```powershell
.\Controller\Tests\ForkliftPcTest.exe --fake 0
if ($LASTEXITCODE -ne 2) { throw "포트 범위 검사 실패" }
```

기존 시험은 초기 상태가 도착하는 즉시 허가 신호가 두 번 왔는지 검사했습니다. 첫 상태가 두 번째 신호보다 빨리 도착하면 정상 연결도 실패할 수 있었습니다. 지금은 최대 800 ms 동안 두 번째 수신을 기다립니다. 전방 IR 조회 명령의 송신 검사도 추가했습니다. 이 시험은 실제 스레드와 로컬 소켓을 사용하므로 시스템 부하의 영향을 받을 수 있습니다.

## 가상 지게차를 화면에서 조작하기

빌드 후 첫 번째 PowerShell 창에서 모의 장치를 실행합니다.

```powershell
.\Controller\Tests\ForkliftPcTest.exe --fake 5555
```

두 번째 창도 저장소 루트에서 엽니다.

```powershell
.\Controller\ForkliftPc.exe --sim 5555
```

1. 목록에서 **tcp:5555 · 시험용 가짜 지게차**를 선택하고 연결합니다. 실제 COM 포트는 선택하지 않습니다.
2. 포크 내림을 잠깐 누른 뒤 놓고 준비 완료를 선택합니다.
3. 상차 2와 하차 B를 선택합니다. 선택 표시를 확인하고 작업을 시작합니다.
4. 이동 중 비상 정지를 눌러 응답을 확인합니다. 계속 진행을 1초 누르면 모의 작업이 재개됩니다.
5. 창을 닫고 첫 터미널에서 Ctrl+C로 종료합니다.

실행 시 생성되는 통신 기록은 기기 정보가 포함될 수 있어 공개 대상에서 제외했습니다. 가상 장치는 통신 상대를 흉내 내며 Arduino 코드를 직접 실행하지 않습니다.
