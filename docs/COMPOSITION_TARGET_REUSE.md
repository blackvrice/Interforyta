# P10-02 첫 최적화 후보 — Source-over 합성 타깃 재사용

[제품 기준선](PRODUCT_BASELINE.md)의 GTX Settings native command recording 단계가 큰 것을 근거로, 고정 SDK가 매 프레임 생성하는 세 RGBA16Float 타깃을 독립적으로 최적화한다. 명령 목록 자체의 재사용은 SDK `begin()`이 참조를 정리하기 전까지 GPU 자원과 swapchain buffer를 보유하므로 별도 수명·성능 비교가 필요하다. 이번에는 command list·upload buffer·layout·shader·draw count를 그대로 유지한다.

## 후보와 수명 계약

`Options::reuse_composition_targets`는 기본 false인 opt-in. 동일 physical extent에서 세 장을 재사용한다. source-over clear와 resolve는 동일 순서로 제출되는 단일 queue에 있으므로 추가 CPU fence 대기 없이 다음 frame이 기존 scratch를 덮어써도 이전 readback/resolve의 결과가 유지된다. 독립 Readback buffer 및 외부 Viewport 이미지는 재사용하지 않는다. 다른 크기는 새 set 전량 성공 뒤 교체하며 이전 in-flight SDK 제출이 해당 native 자원을 유지한다. 한 extent·세 장·명목 RGBA16Float texel 64MiB만 유지한다. 64MiB 초과는 uncached 경로에서 처리하며 기존 작은 재사용 set은 그대로 둔다. 재생성 device는 이전 캐시를 정리한다. `FrameStatistics`로 실제 0/3 생성/재사용을 계측한다.

기존 불투명 직접 합성 Media/Game은 source-over scratch를 사용하지 않는 고정 표면 대조군이다. 그래프·영상·입력·Pixel correctness는 그대로 확인한다.

## 사전 비교 정책

- 같은 Release executable, GraphicsSDK pin, exact adapter ID, extent/DPI, 참조 pixel fingerprint 및 동일 제품 workload에서 fresh/reuse를 비교한다.
- 두 모드마다 validation-on correctness를 먼저 실행한다. 성능은 기존 P10-01과 같은 validation-off 및 기본 8 warmup, 40 cycle. Settings는 각 adapter에서 4쌍을 새 프로세스로 실행하며 AB/BA 순서를 번갈아 배치한다. Media/Game은 한 쌍씩 별도 no-op 대조를 수행하며 채택 통계에 포함하지 않는다.
- 각 쌍의 P50/P95/P99 상대 변화(후보/기준−1)를 구하고 중앙값을 사용한다. 시간 범위는 WM_PAINT(Settings) 및 SDK profiled Present(편집기), GPU UI composition pass로 P10-01과 같다. GPU completion wait 및 memory는 별도 지표다.

| 채택 조건 | 고정 기준 |
|---|---|
| GTX Settings recording P50 | 세 workload 각각 15% 이상 개선, 4쌍 중 3쌍 이상 개선 |
| GTX Settings CPU frame P50 | 세 workload 중 두 개 이상 10% 이상 개선 및 3/4쌍 개선; 각 workload 10% 초과 후퇴 금지 |
| WARP Settings CPU frame | P50 후퇴 10% 이하, P95 후퇴 20% 이하 |
| 비용 | 각 pair의 native resource 증가 정확히 3개, 실제 allocation peak 차이 ≤8MiB, PrivateUsage peak 차이 ≤32MiB |

모든 조건을 충족하면 `adopt_opt_in`, 그렇지 않으면 `not_adopted`로 기록한다. 별도 모드/다른 adapter/4쌍 미만은 `diagnostic_only`다. 후보는 opt-in으로만 평가하며 결과에 따라 기본 동작을 바꾸지 않는다. 비교 기준을 결과에 맞춰 완화하지 않는다.

```powershell
python tools/compare_product_baseline.py --build-dir out/product --output out/settings-ab --app settings --rounds 4 --cycles 40
python tools/compare_product_baseline.py --build-dir out/product --output out/media-ab --app media --rounds 1 --cycles 40
python tools/compare_product_baseline.py --build-dir out/product --output out/game-ab --app game --rounds 1 --cycles 40
```

원래 P9-06 표면 변동·타 플랫폼·G10은 이 비교가 대체하지 않는다.

## 실행 결과 — 2026-11-26

GTX 1660 SUPER(621.01)·WARP, Windows 11 build 26300, Intel Core i7-14700K, MSVC 19.44 Release, SDK pin `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`. 8쌍(각 adapter 4), fresh/reuse 16회 측정과 4개 correctness gate를 통과했다. Settings 1,920 Present·235,622,400 pixels, 520×236/96 DPI 및 두 픽셀 지문 `b9acc5afdc57e9f5`·`44dc8fa678e6cb36`가 같은 기준선이었다. fresh의 실제 새 합성 타깃 2,880개, reuse의 신규 0/재사용 2,880개(측정 프레임만). draw/scissor/upload/submission 카운터를 paired raw에서 전부 대조했다.

| 장치 | workload | CPU frame P50 fresh→reuse (ms) | paired CPU P50 변화 | paired CPU P95 변화 | paired CPU P99 변화 | recording P50 fresh→reuse (ms) | paired recording P50 변화 |
|---|---|---:|---:|---:|---:|---:|---:|
| warp | popup_close | 0.845 → 0.599 | -29.20% | -19.01% | -36.98% | 0.334 → 0.108 | -67.90% |
| warp | popup_open | 0.900 → 0.645 | -28.53% | -30.63% | -14.19% | 0.320 → 0.108 | -66.43% |
| warp | steady | 0.811 → 0.568 | -30.94% | -23.56% | -37.85% | 0.317 → 0.104 | -66.86% |
| hardware | popup_close | 1.959 → 1.184 | -39.57% | -29.01% | -12.36% | 1.270 → 0.591 | -53.50% |
| hardware | popup_open | 2.098 → 1.249 | -39.40% | -42.48% | -47.47% | 1.341 → 0.598 | -55.11% |
| hardware | steady | 1.956 → 1.182 | -38.07% | -32.04% | -30.91% | 1.324 → 0.588 | -54.28% |

절대값은 라운드 P50의 중앙값, 상대값은 각 쌍의 상대 변화의 중앙값이라 두 값의 단순 비율과는 다를 수 있다. 세 workload 모두 양쪽 장치에서 CPU/recording P50이 4/4쌍 개선됐다. 과거 P10-01의 계측 절대값을 현재 실행의 fresh로 재귀속하지 않고 인접 AB/BA 대조를 사용했다. 전체 단계/quantile/분산·GPU pass·completion wait는 raw 및 summary를 참조한다.

| 비용 | WARP | GTX |
|---|---:|---:|
| 추가 native 타깃 수 | +3 | +3 |
| 실제 allocation bytes 차이 | +2,949,120 (2.81MiB) | +3,342,336 (3.19MiB) |
| pair별 PrivateUsage peak 차이 | -5.98~-2.31MiB | -2.00~+1.25MiB |

사전 정책 5개 모두 통과: `gtx_record_all_workloads`, `gtx_cpu_improves`, `gtx_cpu_no_regression`, `warp_cpu_no_regression`, `bounded_memory_cost`. **채택 판정 `adopt_opt_in`**. 기본 renderer 옵션이나 일반 앱 진입점은 변경하지 않고 사용자가 `--reuse-composition-targets`로 선택하는 형태다. 다른 제품·플랫폼 전체의 성능 향상 또는 일반적인 FPS 개선이라 주장하지 않는다.

### Media/Game 부정 대조

두 앱에서 각 장치/모드 1쌍씩, correctness 8개, 측정 8회·2,240 Present·110,484,320 pixels. 두 모드마다 합성 타깃 생성/재사용 카운터 모두 0, paired native 할당 차이 0, 참조 지문·draw/scissor/upload/submission 카운터 동일. 따라서 측정 시간 차이를 이 최적화 효과로 해석하지 않는다. 예를 들어 Media/GTX CPU P50은 +9.15%, Game/GTX는 -12.52%로 달랐다. 이 결과는 정상 편집기 상태의 계측 변동을 보여 주며 사전 정책의 독립 대조(`diagnostic_only`)로 보존한다.

[비교 원자료와 판정](../benchmarks/results/phase10/2026-11-26/composition-reuse-01/manifest.json). SDK pin·GraphicsSDK 별도 저장소·Sandbox는 변경하지 않았다.

## 최종 회귀 검증

- 집중 Release 11/11, 전체 Release 115/115(162.21초, 실패/건너뜀 0), 설치 Core-only 소비자 Media 2/2·Game 4/4 통과.
- WARP cache 전용 회귀 8,643,321 pixels(동시 frame·크기 전환·oversize·device recovery 포함), GTX validation-on 2,201,337 pixels(동시 frame·서로 다른 extent·resize/lifetime 포함).
- 기본 ASan RelWithDebInfo 집중 11/11 통과; 계측 시간은 Release 성능 자료로 사용하지 않는다.

실제 Settings 사용 옵션: `gui_sdk_settings.exe --reuse-composition-targets`. P10-02의 첫 opt-in 후보는 완료했으며 작업 ID 자체는 후속 후보와 플랫폼 수용 때문에 **진행중**이다.
