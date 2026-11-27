# P10-02 마지막 독립 후보 — glyph batching · prepared geometry · Settings layout

[이전 세 후보](COMMAND_LIST_REUSE.md)와 [Media 수용 경계](MEDIA_GUI_HANDLE_DIAGNOSTIC.md)를 보존한다. 이 세 후보는 각각 새 비교에서 기존 composition/upload/command reuse를 끈 상태로 분리 평가한다. 기본값은 모두 false이며 서로 다른 후보를 섞어 원인을 혼동하지 않는다.

## 구현과 평가 범위

- `--batch-clipped-glyphs` / `Options::batch_clipped_glyphs`: 정수 픽셀 glyph quad와 1:1 atlas texel rectangle을 동일한 오프셋으로 절단하고 원래 draw 순서를 유지한다. adjacent viewport-scissor draw는 기존 batching으로 합쳐진다. 별도 GPU state나 색 계산 변경 없음. 원래 제품 Settings의 draw 2/scissor 0, Game/Media의 직접 viewport draw 1/scissor 0은 개선 기회가 없으므로 같은 제품의 짧은 smoke는 **부정 대조**다. 실제 잘린 글리프가 많은 96개 셀·겹친 반투명 fill/글리프의 독립 offscreen 화면(384×196)에서 4쌍×40 frame·8 warmup·AB/BA, 새 Renderer/mode, 같은 pixel stream, exact adapter 및 SDK pin을 비교한다. 이 독립 workload가 기존 제품이나 평균 FPS를 대표한다고 주장하지 않는다.
- `--reuse-prepared-geometry` / `Options::reuse_prepared_geometry`: `recordDisplay`의 exact RenderCommand stream·target·DPI·viewport bounds·atlas revision으로 2개 geometry를 보관(명목 2MiB/entry, 총 4MiB). geometry만 보관하고 viewport/image native handle·frame ticket은 보유하지 않는다. 매 호출의 viewport owner/generation 검증은 그대로, 직접/일반 합성 선택과 실제 texture는 현재 image에 대한 기존 경로를 사용한다. font/atlas reset 및 device generation 시 삭제. 기존 동기 offscreen pixel cache는 변경하지 않는다. 준비 entry 할당 실패 시 fresh 경로를 사용한다.
- `--reuse-settings-layout`: Settings 애플리케이션에만 적용. 반복 popup open/close의 동일 mounted tree revision, component handle, exact non-intrinsic LayoutStyle descriptor를 최대 2개/64 nodes per entry로 보유한다. viewport/style/tree 변화는 exact key miss. 진단/Inspector는 실제 `measureLayout`을 수행한다. Core의 범용 `LayoutCache` 계약과 기존 steady layout skip을 유지한다. `LayoutStyle` 값 동등성만 추가했다. 저장된 layout 사용 시간도 기존 layout timing에 포함한다.

## 사전 판정 (측정 시작 전에 고정)

| 후보 | 실제 비교 | 기준 |
|---|---|---|
| Batching | 잘린 글리프 별도 4쌍×40 frames(양 adapter); 기존 제품 smoke 1쌍×2 cycles | 실제 draw/scissor 감소 및 완전 동일 pixel/geometry bytes, native delta 0. 별도 screen의 GTX submit P50 ≥15% 감소(3/4쌍 이상); 양 adapter complete P50 paired 중앙 증가 ≤10%, pair별 추가 process PrivateUsage ≤32MiB. 기존 제품 no-op이면 전역 제품 채택은 하지 않고 isolated 결과를 기록한다. |
| Geometry | Settings 및 Game 양 adapter 각각 4쌍×40 cycles; Media smoke | GTX 각 workload prepare P50 ≥25% 감소 및 3/4쌍 개선; GTX CPU P50 ≥5% 감소(Settings 2/3, Game 1/1) 및 3/4쌍; 각 pair hit ≥50%. |
| Layout | Settings 양 adapter 각각 4쌍×40 cycles | GTX popup-open/close layout P50 각각 ≥20% 감소·3/4쌍, 절대 paired P50 절약 ≥0.002ms; 각 pair popup layout hit ≥90%. |

Geometry/Layout 공통: 동일 binary, exact adapter, validation-on correctness 두 mode, 8 warmup, AB/BA, Release validation-off, 동일 pixel 지문 및 draw/scissor/upload/submission. CPU P50/P95 paired 중앙 후퇴 각각 ≤10/20% (양 adapter), process CPU/cycle 평균과 cycle wall P50 각각 ≤+10%, native delta 정확히 0, private peak 추가 ≤32MiB(geometry)/16MiB(layout), bounded working set. 4쌍 미만은 `diagnostic_only`. 사전 조건을 충족하지 못하면 `not_adopted`; 수치가 부족해도 기준을 완화/반복하지 않는다. Media의 장시간 USER handle gate를 유지하며 smoke만 수행한다.

```powershell
python tools/compare_product_baseline.py --build-dir out/product --output out/batch-smoke --candidate batch --app all --rounds 1 --cycles 2
python tools/compare_product_baseline.py --build-dir out/product --output out/geometry-settings --candidate geometry --app settings --rounds 4 --cycles 40
python tools/compare_product_baseline.py --build-dir out/product --output out/geometry-game --candidate geometry --app game --rounds 4 --cycles 40
python tools/compare_product_baseline.py --build-dir out/product --output out/layout-settings --candidate layout --app settings --rounds 4 --cycles 40
```

## 실행 결과 — 2026-11-27

Windows 11 build 26300, Intel Core i7-14700K, GTX 1660 SUPER 621.01 및 WARP, MSVC Release, SDK pin `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`. 14쌍의 제품 smoke 및 양 mode validation-on correctness 28개, 본 24쌍의 mode별 correctness 12개를 모두 통과했다. 현재 인접 A/B의 binary SHA, exact adapter, SDK/extent/DPI/참조 지문·workload 카운터를 독립 raw replay로 확인했다. 이전 P10-01과 adapter LUID는 WARP 106983→106906, GTX 96614→96547로 구분한다.

### Batching — 독립 화면 (제품 채택 통계 아님)

| adapter | draw/frame fresh→batch | scissor/frame | CPU submit P50 paired 변화 | CPU complete P50 paired 변화 | drained native 추가 | private checkpoint delta (MiB) |
|---|---:|---:|---:|---:|---:|---:|
| warp | 193 → 2 | 191 → 0 | -23.01% | -20.70% | 0 | -13.80~-11.32 |
| hardware | 193 → 2 | 191 → 0 | +3.02% | -1.55% | 0 | -0.76~2.36 |

8쌍·640 frames·48,168,960 pixel checks (warmup 제외), geometry upload bytes/frame 20,028 동일, 같은 adapter 안에서 모든 픽셀을 independent fresh reference와 직접 비교했다. WARP·GTX의 pixel hash 자체는 서로 달랐으므로 cross-adapter pixel equality를 주장하지 않는다. draw 98.96% 감소에도 GTX CPU submit P50이 +3.02%라 사전 15% 개선 gate 미달. isolated `not_adopted`; 기본 제품 6개 smoke group은 clipped glyph 0·draw/scissor 변화 0(no-op), `diagnostic_only`. CPU submit은 준비·기록·제출을 포함하고 complete는 readback 대기까지 포함하며 GPU timestamp가 아니다. private 값은 mode 종료 checkpoint이며 같은 프로세스 새 Renderer AB/BA를 사용했다. standalone receipt에는 실행 파일 SHA를 저장하지 않았으므로 binary digest는 null로 둔다. 측정 뒤의 테스트 보강은 benchmark 함수에 영향을 주지 않았다. 제품 A/B는 별도로 executable SHA를 보유한다.

재집계: `python tools/compare_clipped_batch.py --input <raw-directory> --output <new-summary.json>` (독립 replay가 원래 summary와 동일).

### Geometry/Layout — 실제 제품 24쌍

24쌍 · 9,600 Present · 659,527,680 검증 픽셀. 아래의 절대값은 각 mode round P50 중앙값, 변화는 pair별 상대 변화 중앙값이며 직접 비율과 다를 수 있다. 음수는 감소.

| 후보 / 장치 | workload | 목표 단계 P50 fresh→reuse (ms) | paired 단계 변화 | CPU frame P50 fresh→reuse (ms) | paired CPU P50 | CPU P95 |
|---|---|---:|---:|---:|---:|---:|
| geometry-settings/settings-hardware | popup_close | 0.2465 → 0.0052 | -97.75% | 2.9577 → 2.4045 | -13.88% | -3.67% |
| geometry-settings/settings-hardware | popup_open | 0.3512 → 0.0057 | -98.28% | 3.0217 → 2.5091 | -13.37% | -12.75% |
| geometry-settings/settings-hardware | steady | 0.2460 → 0.0041 | -98.20% | 2.8700 → 2.4795 | -10.63% | -6.40% |
| geometry-settings/settings-warp | popup_close | 0.2419 → 0.0060 | -97.48% | 1.3334 → 1.0620 | -19.02% | -16.80% |
| geometry-settings/settings-warp | popup_open | 0.3518 → 0.0061 | -98.24% | 1.4318 → 1.0716 | -24.66% | -23.86% |
| geometry-settings/settings-warp | steady | 0.2518 → 0.0046 | -98.10% | 1.2715 → 1.0294 | -20.51% | -13.70% |
| geometry-game/game-hardware | editor_cycle | 0.0046 → 0.0033 | -30.83% | 1.2045 → 1.3415 | +11.81% | +58.67% |
| geometry-game/game-warp | editor_cycle | 0.0075 → 0.0039 | -52.81% | 0.6738 → 0.6240 | -11.02% | +18.68% |
| layout-settings/settings-hardware | popup_close | 0.0075 → 0.0023 | -69.63% | 2.1663 → 2.1431 | -1.50% | -6.21% |
| layout-settings/settings-hardware | popup_open | 0.0079 → 0.0027 | -65.11% | 2.1100 → 2.1659 | +2.18% | -10.32% |
| layout-settings/settings-hardware | steady | — | — | 2.0835 → 2.0937 | -0.19% | +5.83% |
| layout-settings/settings-warp | popup_close | 0.0100 → 0.0034 | -65.77% | 1.1631 → 1.0935 | -7.59% | -9.80% |
| layout-settings/settings-warp | popup_open | 0.0100 → 0.0040 | -60.07% | 1.2137 → 1.1815 | -6.88% | +1.49% |
| layout-settings/settings-warp | steady | — | — | 1.1118 → 1.0857 | -5.00% | -9.66% |

| 후보 / 장치 | 실제 hit | retained geometry entries/bytes · layout entries | native Δ | private peak Δ (MiB) | cycle wall P50 변화 | process CPU/cycle 평균 변화 |
|---|---:|---:|---:|---:|---:|---:|
| geometry-settings/settings-hardware | 480 (100.00~100.00%) | 2/31,149 · 0 | 0 | -0.66~0.70 | -1.09% | -41.86% |
| geometry-settings/settings-warp | 480 (100.00~100.00%) | 2/31,149 · 0 | 0 | -1.00~3.34 | +0.12% | +2.97% |
| geometry-game/game-hardware | 1,440 (100.00~100.00%) | 2/376 · 0 | 0 | -0.73~3.82 | +8.26% | +6.45% |
| geometry-game/game-warp | 1,440 (100.00~100.00%) | 2/376 · 0 | 0 | -0.44~0.45 | +0.18% | +8.95% |
| layout-settings/settings-hardware | 320 (100.00~100.00%) | 0/0 · 2 | 0 | -1.39~0.79 | -3.30% | +10.76% |
| layout-settings/settings-warp | 320 (100.00~100.00%) | 0/0 · 2 | 0 | -2.82~0.37 | -0.46% | +306.68% |

| 후보/제품 | 결정 | 통과 | 미달 |
|---|---|---:|---|
| geometry-settings | `adopt_opt_in` | 6/6 | 없음 |
| geometry-game | `not_adopted` | 4/6 | cpu_no_regression, gtx_cpu_improves |
| layout-settings | `not_adopted` | 5/6 | whole_cycle_cost |

Geometry Settings는 GTX prepare 97.75~98.28%·CPU 10.63~13.88% 감소, 2개 31,149 bytes 명목 working set으로 모든 기준 통과. **옵션 채택**. Game은 GTX prepare -30.83%에도 CPU P50 +11.81%·P95 +58.67%로 미채택. Layout는 GTX popup P50 65.11~69.63% 감소 및 absolute 절약 조건을 충족했으나 전체 process CPU/cycle 평균 paired 중앙값 GTX +10.76%, WARP +306.68%로 허용 범위 초과. CPU tick 분포와 원자료를 기록하며 이러한 차이를 cache의 단독 인과나 안정된 회귀 크기로 주장하지 않는다. **미채택**. Media geometry는 두 장치 smoke 100% hit 및 correctness 통과, 장시간 USER gate 미완료이므로 채택 보류.

### 실제 선택 옵션 조합 확인

Settings `--reuse-composition-targets --reuse-upload-buffers --reuse-prepared-geometry`, Game `--reuse-upload-buffers`. 양 adapter validation-on correctness 및 2 cycle validation-off smoke(총 48 Present)의 참조 지문과 독립 fresh workload 카운터를 대조했다. 이는 옵션의 조합 정확성 확인이지 조합의 새로운 성능 채택 실험은 아니다. 기본값은 계속 false이며 미채택 옵션은 실험 모드로만 보존한다.

[원자료/manifest](../benchmarks/results/phase10/2026-11-27/preparation-final-01/manifest.json).

## 회귀 검증

- WARP 1,985,529 및 GTX validation-on 1,835,001 pixels(4 DPI 합계 draw 497→8, scissor 489→0, viewport 변경/atlas reset·WARP device recovery). Settings Core layout style·tree·resize·Inspector 진단 exact 결과 검증. Python baseline 9/9, comparison 6/6.
- 전체 Release: 120/120 통과(실패/오류/중지/건너뜀 0).
- Core 설치 Media: 2/2 통과(실패/오류/중지/건너뜀 0).
- Core 설치 Game: 4/4 통과(실패/오류/중지/건너뜀 0).
- ASan 집중: 16/16 통과(실패/오류/중지/건너뜀 0).

최종 범위 및 나머지 제품/플랫폼 gate는 [P10-02 완료 판정](P10_02_COMPLETION.md)에 구분한다.
