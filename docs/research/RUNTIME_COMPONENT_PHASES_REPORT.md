# P1-11 화면 밖 시작·생성·배치·상태 계측

[후속 GDI 검증](RUNTIME_PREVIEW_GDI_REPORT.md)은 격리 데스크톱의 창을 사용해 별도로 실행했다.

Qt Quick, Slint, Dear ImGui, RmlUi의 실제 R4 구현에서 시작·어댑터 호출·관찰·그리기·RGB 반환의 경계를 기록했다. 100·1,000·10,000개 구성 요소를 각각 새 프로세스에서 실행했다. [등록 규약과 시간 경계](RUNTIME_COMPONENT_PHASES_PROTOCOL.md) · [본 계측 원자료](../../benchmarks/results/runtime-components/2026-11-23/phases-01/summary.json)

파일럿 네 프로세스에서 요청 48개를 통과했다. 본 수집은 36개 새 프로세스와 요청 432개를 검증했다. 준비 144개와 측정 288개를 분리했고, 나노초 원자료에서 집계 540개와 CSV 432행을 재계산했다. 각 프로세스의 첫 cycle에서 캡처한 프레임 144장을 기존 R4 픽셀 검사로 확인했다. [파일럿 원자료](../../benchmarks/results/runtime-components/2026-11-23/phases-pilot-01/summary.json) · [요청별 CSV](../../benchmarks/results/runtime-components/2026-11-23/phases-01/requests.csv)

기존 headless·숨긴 Win32 미리보기·RGB pilot 12프로세스와 전체 Release CTest 137개·Python 466개를 통과했다. [검증과 해시](../../benchmarks/results/runtime-components/2026-11-23/phases-audit-01.json)

## 관측한 시간

아래 값은 ms다. 시작은 조건별 새 프로세스 3개의 중앙값이다. 요청은 각 프로세스의 측정 두 번에서 구한 중앙값을 세 프로세스에 걸쳐 다시 집계했다. 처음 렌더링할 때의 초기화 비용은 시작에 포함되며 각 요청의 정상 반복 집계에는 준비 cycle을 제외했다.

| 구성 요소 | 대상 | main→첫 검증 RGB | create→RGB | 좁은 배치 준비 호출 | 상태 변경 호출 |
|---:|---|---:|---:|---:|---:|
| 100 | Qt Quick | 67.217 | 9.991 | 0.023 | 0.301 |
| 100 | Slint | 203.056 | 96.377 | `null` | 0.004 |
| 100 | Dear ImGui | 242.134 | 3.801 | `null` | 0.000 |
| 100 | RmlUi | 237.220 | 4.565 | 0.477 | 0.041 |
| 1000 | Qt Quick | 101.259 | 40.939 | 0.405 | 0.540 |
| 1000 | Slint | 240.510 | 117.314 | `null` | 0.010 |
| 1000 | Dear ImGui | 258.880 | 3.880 | `null` | 0.001 |
| 1000 | RmlUi | 262.365 | 10.091 | 3.556 | 0.030 |
| 10000 | Qt Quick | 456.692 | 434.893 | 18.487 | 2.748 |
| 10000 | Slint | 261.627 | 170.856 | `null` | 0.013 |
| 10000 | Dear ImGui | 227.837 | 4.603 | `null` | 0.001 |
| 10000 | RmlUi | 297.686 | 91.888 | 53.695 | 0.054 |

`layout_hook_ms`는 Qt Quick의 deferred delete·`forceLayout`, RmlUi의 `Context::Update` 호출 영역이다. Slint의 lazy tree 탐색과 Dear ImGui 버튼 제출에는 단독 경계가 없어 원자료에 `null`로 남겼다. Qt/Slint는 소프트웨어 렌더러로, Dear ImGui/RmlUi는 숨긴 OpenGL 프레임버퍼로 실행했다. OpenGL 호출 시간에는 기존 draw·texture 계수 오버헤드가 포함되고 RGB 반환에는 GPU 작업 대기가 포함될 수 있다. 프레임워크의 순수 내부 배치·생성 시간과 GPU 실행 시간은 이번 범위의 결측이다.

## 남은 검증과 재실행

실제 창의 표시 경계는 작업 PC에서 별도 실행할 조건이 필요하다. 기존 R1의 시작→관찰 마커와 이 실험의 `main`→첫 RGB는 끝점이 다르다. 여기서는 실제 창 GDI 완료와 화면 표시 장치의 시간은 `null`이다. [P1-11 상태](../ROADMAP_STATUS.md#p1-11) · [R1 시작 관찰](RUNTIME_STARTUP_REPORT.md)

네 프레임워크를 켠 Windows Release 빌드에서 먼저 `--pilot`으로 확인한다. 본 수집은 플래그를 빼고 별도 출력 경로를 지정한다. `--work`는 RGB 원본을 검사할 작업 디렉터리다.

```powershell
python tools/runtime_component_phases.py --build out/p111-native --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --output out/p111-check --work out/p111-frames --pilot
python tools/runtime_component_phases.py --output out/p111-check --audit
```
