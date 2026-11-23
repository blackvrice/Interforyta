# P1-13 화면 밖 계측 비용과 지표 지원

[후속 D3D12 메모리 예산 검증](D3D12_MEMORY_BUDGET_REPORT.md)은 별도 GraphicsSDK 렌더러에서 OS 프로세스·어댑터 세그먼트 값을 수집했다.

Qt Quick, Slint, Dear ImGui, RmlUi의 R4 호스트에서 선택 계측을 끈 기준과 리소스·GPU·draw/upload 설정을 각각 반복했다. 같은 구성 요소 수·대상·회차 내에서 이미지가 일치하는 조건만 비교했다. [계측 경계와 규약](RUNTIME_OBSERVER_PROTOCOL.md)

파일럿 20개 프로세스와 요청 880개를 검증했다. 본 수집은 **120개 새 프로세스, 요청 5,280개**를 검증했다. 준비 1,440개를 분리하고 측정 3,840개를 집계했다. 24묶음에서 설정별 네 PPM 해시가 일치했고, 기준 설정과의 대응 차이 96건 및 CSV 5,280행을 원자료에서 다시 계산했다. 측정 중 GPU 쿼리 768건과 프로세스 CPU 차이 1,536건을 보존했다. 프로세스 CPU 표본 679건은 0으로 관찰됐다. [파일럿](../../benchmarks/results/runtime-components/2026-11-23/observer-pilot-01/summary.json) · [본 수집 원자료](../../benchmarks/results/runtime-components/2026-11-23/observer-01/summary.json) · [요청별 CSV](../../benchmarks/results/runtime-components/2026-11-23/observer-01/requests.csv) · [환경](../../benchmarks/results/runtime-components/2026-11-23/observer-environment-01.json)

기존 네이티브 경로 20개 프로세스와 전체 Release CTest **139개**, Python **483개**를 통과했다. [회귀와 해시 감사](../../benchmarks/results/runtime-components/2026-11-23/observer-audit-01.json)

## 지원 지표와 실제 API 경과

구성 요소 10,000개의 상태 변경에서 전체 설정을 켠 세 프로세스의 중앙값을 다시 집계했다.

| 대상 | Win32 요청 전 µs | Win32 RGB 후 µs | OpenGL RGB 읽기 µs | GL 쿼리 결과 호출 µs | GPU 쿼리 ms |
|---|---:|---:|---:|---:|---:|
| Qt Quick | 0.700 | 5.150 | `null` | `null` | `null` |
| Slint | 0.550 | 5.350 | `null` | `null` | `null` |
| Dear ImGui | 0.650 | 3.600 | 1454.850 | 24.150 | 0.018 |
| RmlUi | 0.600 | 5.800 | 1602.450 | 31.650 | 0.018 |

GL_TIME_ELAPSED는 GPU 쿼리 결과다. OpenGL 읽기와 결과 수집의 경과는 CPU 쪽 호출 시간을 나타낸다. 프로세스 CPU는 Windows 누적 카운터 차이이고, private bytes와 working set은 두 시점의 프로세스 값이다. OpenGL upload는 래퍼가 관찰한 클라이언트 RGBA8 payload다. 드라이버 내부 전송량과 VRAM은 결측으로 유지했다.

## 대응 설정 차이

같은 10,000개 상태 변경에서 요청→RGB 중앙값의 대응 차이를 구한 뒤 세 회차 중앙값을 기록했다. 단위는 ms다. 소프트웨어 경로에서 GPU·draw/upload만 켜는 설정은 해당 API를 실행하지 않는 대조 조건이다.

| 대상 | 리소스만 | GPU만 | draw/upload만 | 전체 |
|---|---:|---:|---:|---:|
| Qt Quick | -0.414 | -0.103 | +1.131 | -0.220 |
| Slint | -0.207 | -1.502 | -0.792 | -1.672 |
| Dear ImGui | +0.010 | +0.259 | +0.129 | +0.172 |
| RmlUi | -1.853 | +0.223 | -0.544 | -2.008 |

위 차이에는 프로세스 간 스케줄링과 캐시, 동기화 상태가 반영된다. 같은 호스트에서도 작업 종류와 회차에 따라 부호가 바뀔 수 있다. Windows 리소스 조회 자체는 요청→RGB 경계 밖에 있어 직접 API 경과를 함께 본다. 소프트웨어 렌더러의 GPU와 GL 호출 값은 결측이다. Slint의 GPU 전용 대조 조건에서도 약 −1.50ms가 관찰됐다. 이 조건에 GPU 쿼리 호출은 없으므로 대응 차이의 규모를 해석할 때 이 변동도 함께 본다.

## 재실행과 남은 조건

```powershell
python tools/runtime_observer.py --build out/p113-native --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --output out/p113-pilot --work out/p113-rgb --pilot
python tools/runtime_observer.py --output out/p113-pilot --audit
```

실제 입력→표시를 검증하려면 표시 환경을 확보하고 외부 관찰 장치에서 입력 트리거와 화면 광도 변화를 같은 시계로 기록해야 한다. 앱 내부 GDI 완료는 별도 경계로 수집한다. [P1-13 상세 현황](../ROADMAP_STATUS.md#p1-13)
