# 사전 고정 벤치마크 규약 v1

원칙: 기능 동등성 → 시각 결과 → 같은 작업량 → 계측. 충족하지 못한 결과는 탐색 자료로만 저장한다.
단위는 CPU/GPU ms, 메모리 bytes, process CPU %, 작업 시간 seconds다.

| ID | workload | 반복 계획 | 구분 |
|---|---|---|---|
| START | 별도 process start→first window/interactive | fresh process 10회 | 설치/학습/빌드 시간 제외 |
| CREATE | 100/1,000/10,000 widgets | warmup 30, samples 300 | 객체 생성/layout/render 각각 |
| LAYOUT | nested row/column, grid, resize, partial/full | 30/300 | layout과 render preparation 분리 |
| STATE | single, 1,000 bindings, computed, model batch | 30/300 | notification 수/구독 해제 확인 |
| LIST | 10k/100k, scroll/select/update | 30/300 | realized rows와 모델 크기 분리 |
| ANIM | transform/opacity/scroll | 120/600 | VSYNC/frame cap/backend 기록 |
| IDLE | unchanged/background/minimized | 각 30초, 3회 | timer/event wakeups, CPU 분리 |

P50/P95/P99는 원시 samples에서 nearest-rank로 계산. 표본 표준편차와 min/max를 함께 보고한다.
300개 미만 표본은 탐색적이다. bootstrap CI는 후속 반복 수를 확보한 뒤 추가한다.
메모리는 현재 working set과 process lifetime peak를 혼동하지 않는다. GPU query를 쓰지 못하면
gpu_ms=null이다. CPU submit 또는 전체 frame time으로 GPU 시간을 대체하지 않는다.

TTFA/TTFI/TFC/TTM/TTD는 별개 milestone이다. 편집 시작/끝 관찰이 없으면 null.
Build latency는 timed subprocess와 exit code로 저장. first interactive를 단순 process 실행 성공으로
대체하지 않는다. Preview latency는 파일 변경 시각과 화면 반영의 관찰이 둘 다 있어야 한다.

비교는 같은 OS/compiler/release, 같은 fonts/controls, screenshot 승인 후에만 허용한다.
현재 master ImGui와 RmlUi의 OpenGL baseline을 다른 backend와 비교하면 backend confound를 명시한다.
GPU timestamp 범위, VSYNC, cap, monitor Hz가 다르면 순위에 합치지 않는다.

결과 형식은 `benchmarks/results/`와 tools runner를 사용한다. 실패/timeout도 보존.
필수 metadata: experiment ID/date/framework+pin/fixture version/source commit/dirty state/OS/CPU/GPU/
RAM/compiler/config/workload/warmup/samples/backend/vsync/cap/validation/failure/exclusion.
미확보 값은 null과 이유를 함께 넣는다.

## Phase 3 평가 모델 (결과 전에 고정)

생산성 25%, API/타입 안전성 20%, runtime 20%, 디자인 15%, 유지보수 10%, tooling 10%.
정량 점수는 동등 과제의 best/raw * 100 (낮을수록 좋은 지표), 정성 0/25/50/75/100 rubric:
불가/대부분 수동/기본 구현/일반 과제 원활/고급 과제까지 검증.
결측은 0으로 대체하지 않고 가중치 커버리지를 표시한다. P0 또는 한 영역이 결측이면 최종 순위 없음.
생산성/성능/디자인을 각각 ±5 percentage points 조정하고 나머지는 비례 조정해 민감도를 본다.
객체 수명, 테스트 가능성, SDK 분리, 입력/접근성 경로, bounded update, 진단 품질 gate는 점수보다 우선한다.
