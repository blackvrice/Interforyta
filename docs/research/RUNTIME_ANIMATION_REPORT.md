# P1-12 화면 밖 연속 스크롤·이동·투명도 계측

Qt Quick, Slint, Dear ImGui, RmlUi에서 60Hz 목표 시각에 맞춰 목록과 표식을 움직였다. 각 프레임에서 실제 화면 밖 RGB를 확인하고, 두 개의 논리 크기와 고정된 11개 렌더 단위의 경로를 기록했다. [과제와 판정 규약](RUNTIME_ANIMATION_PROTOCOL.md) · [R2 목록 요청 결과](RUNTIME_LIST_REPORT.md)

본 수집은 24개 새 프로세스에서 **17,280프레임**을 검증했다. 준비 2,880개를 분리하고 측정 14,400개를 집계했다. 측정 프레임 중 16개가 다음 예정 시각에 도달한 뒤 시작했고 895개의 RGB 반환이 다음 예정 시각을 넘겼다. 기한을 넘긴 결과의 인덱스와 시간도 원자료에 남겼다. 실제 픽셀 표식과 캡처 PPM 48장을 확인하고 CSV 17,280행을 재계산했다. [본 수집 요약](../../benchmarks/results/runtime-list/2026-11-23/anim-01/summary.json) · [프레임별 CSV](../../benchmarks/results/runtime-list/2026-11-23/anim-01/frames.csv) · [환경](../../benchmarks/results/runtime-list/2026-11-23/anim-environment-01.json)

첫 빌드에서 Slint 예약 속성 이름 충돌을 수정했다. 첫 수집 파일럿의 RmlUi는 행 블록이 구성되지 않아 실패했다. 블록 레이아웃을 명시한 뒤에도 마지막 행 외부 40px가 보이는 것을 확인해 RmlUi 고정 클리핑을 적용했다. 수정 후 새 파일럿의 네 프로세스·288프레임을 같은 기준으로 통과했다. [실패한 파일럿](../../benchmarks/results/runtime-list/2026-11-23/anim-pilot-01/summary.json) · [클리핑 픽셀 진단](../../benchmarks/results/runtime-list/2026-11-23/anim-rml-clip-diagnostic-01/summary.json) · [통과한 새 파일럿](../../benchmarks/results/runtime-list/2026-11-23/anim-pilot-02/summary.json)

기존 R4 네 모드 16개 프로세스와 전체 Release CTest **138개**, Python **474개**를 통과했다. [감사와 해시](../../benchmarks/results/runtime-list/2026-11-23/anim-audit-01.json)

## 실행 결과

시간은 ms다. 각 대상·크기 조합에서 프로세스별 P50 세 개의 중앙값을 사용했다. 마지막 두 열은 세 프로세스 모두에서 나온 프레임 수다. 프로세스별 P95/P99·평균·표본 표준편차는 원자료에 남겼다.

| 대상 | 논리 행 | 시작 지연 P50 | 요청→RGB P50 | RGB 간격 P50 | 늦은 시작 | 늦은 RGB |
|---|---:|---:|---:|---:|---:|---:|
| Qt Quick | 10000 | 7.511 | 1.450 | 15.604 | 0 | 98 |
| Qt Quick | 100000 | 7.531 | 1.375 | 15.591 | 3 | 111 |
| Slint | 10000 | 7.497 | 1.808 | 15.609 | 0 | 116 |
| Slint | 100000 | 7.403 | 1.850 | 15.578 | 5 | 128 |
| Dear ImGui | 10000 | 7.509 | 1.573 | 15.624 | 0 | 113 |
| Dear ImGui | 100000 | 7.381 | 1.580 | 15.610 | 7 | 123 |
| RmlUi | 10000 | 7.450 | 1.595 | 15.607 | 0 | 108 |
| RmlUi | 100000 | 7.329 | 1.538 | 15.612 | 1 | 98 |

목록을 중간 위치에서 연속으로 움직이는 고정 작업량이다. 논리 크기가 달라도 같은 11개 렌더 단위를 사용한다. Qt Quick·Slint는 소프트웨어, Dear ImGui·RmlUi는 숨긴 OpenGL 경로다. 요청→RGB에는 플랫폼별 처리와 복사, OpenGL 작업 대기가 들어갈 수 있다. 기한 초과는 예정 시각과 화면 밖 RGB 반환의 차이를 뜻한다. 물리 화면의 프레임 전달, 표시 FPS, VSYNC와 GPU 실행 시간은 결측이다. [RmlUi 시작 프레임](../../benchmarks/results/runtime-list/2026-11-23/anim-01/round-1-rmlui-10000/start.png) · [RmlUi 중간 프레임](../../benchmarks/results/runtime-list/2026-11-23/anim-01/round-1-rmlui-10000/mid.png)

## 재현과 남은 작업

네 프레임워크가 켜진 Windows Release 빌드에서 파일럿을 시작한다. 본 실행에는 플래그를 빼고 새 출력 폴더를 지정한다. `--audit`로 보관본의 원자료·CSV·집계를 다시 검사할 수 있다.

```powershell
python tools/runtime_animation.py --build out/p112-native --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --output out/p112-anim --work out/p112-rgb --pilot
python tools/runtime_animation.py --output out/p112-anim --audit
```

P1-12의 R3 유휴 본 재측정은 전경을 유지할 구간을 확보한 뒤 새 파일럿부터 진행한다. 이 실험의 픽셀과 시간은 R3 유휴 측정과 별도다. [P1-12 상세 현황](../ROADMAP_STATUS.md#p1-12) · [R3 유휴 현황](RUNTIME_IDLE_REPORT.md)
