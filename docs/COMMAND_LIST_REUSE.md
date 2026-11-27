# P10-02 세 번째 최적화 후보 — fence 기반 Command List 재사용

[제품 기준선](PRODUCT_BASELINE.md)에 나타난 native command recording 비용을 대상으로, [합성 타깃](COMPOSITION_TARGET_REUSE.md) 및 [Upload Buffer](UPLOAD_BUFFER_REUSE.md) 재사용을 끈 독립 후보를 검증한다. 기존 Media USER handle gate 미완료는 [분리 진단](MEDIA_GUI_HANDLE_DIAGNOSTIC.md) 결과대로 보존한다. SDK pin은 변경하지 않는다.

## 구조와 수명 계약

- `Options::reuse_command_lists` 기본 false. geometry/offscreen/viewport/surface, texture upload, depth viewport의 단일 제출 queue에서 한 개의 비공개 목록만 보유한다. 완료 fence 확인 없이 allocator를 reset하지 않는다. busy 슬롯이면 기다리지 않고 기존 create/begin 경로를 이용하며 새 목록을 쌓지 않는다.
- 고정 SDK `CommandList::begin()`은 allocator/list reset과 이전 resource binding·native reference 제거를 함께 수행한다. 다음 기록의 resource 할당 전에 완료된 캐시를 빈 recording 상태로 준비하고, 같은 목록의 `begin()`을 중복 호출하지 않는다. 이전 제출의 참조를 GPU 종료 전 없애지 않는다.
- 성공 제출만 generation별 생성/재사용 카운터에 반영한다. 실패한 기록/제출은 local lease를 파괴하고 cache에 넣지 않는다. SDK의 제출 batch가 native lifetime을 소유한다.
- GPU timing 결과는 원래 `PendingFrame::timestamp_commands`가 보유한다. 성공적으로 읽은 뒤에만 cache로 돌려줄 수 있고, discard/failure/retire는 목록을 폐기한다. resize/detach/retire 전에 old backbuffer를 참조하는 cache와 timing을 해제한다. 빈 prepared 목록은 더 이상 backbuffer를 보유하지 않는다. 장치 복구 시 cache와 generation 카운터는 초기화된다.
- drained `resourceStatistics()`에서 완료한 cached recording의 참조를 reset한다. 남는 것은 비공개 allocator/list/descriptor/query heap과 query readback 하나다. 계측된 SDK native resource bytes는 전체 driver 메모리를 뜻하지 않으며 process PrivateUsage를 별도 기록한다. 체크포인트에서 발생할 수 있는 reset 작업 비용을 감추지 않기 위해 전체 process CPU/cycle 및 cycle wall guard를 둘 다 적용한다.
- `FrameStatistics::command_lists_created/reused`는 해당 frame의 성공 제출 하나를, `RendererResourceStatistics`의 누계는 texture upload·3D viewport 제출을 포함한 성공 전체를 계측한다. 보유 `retained_command_lists`는 0 또는 1이며 query ticket은 기존 별도 한 개 제한이다.

## 사전 성능 판정

Settings와 Game Editor는 같은 executable·exact adapter ID·SDK pin·reference fingerprint·extent/DPI·draw/scissor/upload/submission workload, 합성/Upload 재사용 off를 유지한다. WARP 및 GTX 각각 4쌍, AB/BA 순서 교차, 8 warmup 및 40 cycles, validation-on correctness 양 mode 및 Release validation-off 타이밍. Media는 기존 USER gate 때문에 1쌍/2 cycle 진단과 correctness만 실시하며 본 채택 통계에 포함하지 않는다.

| 조건 | 고정 기준 (앱별) |
|---|---|
| GTX recording P50 | 각 workload 15% 이상 개선, 4쌍 중 3쌍 이상 개선 |
| GTX CPU frame P50 | Settings 3개 중 2개, Game 1개에서 5% 이상 및 3/4쌍 이상 개선 |
| GTX CPU 후퇴 한계 | 모든 workload P50 10% 이하 |
| WARP CPU 후퇴 한계 | 모든 workload P50 10% 이하 및 P95 20% 이하 |
| 실제 재사용 | 각 adapter의 모든 pair에서 cycle 성공 제출 기준 50% 이상 |
| 메모리 비용 | 모든 pair 추가 native resource 정확히 1개, allocation >0 및 ≤8MiB, PrivateUsage peak 추가 ≤32MiB, 1 cache slot |
| 전체 cycle 비용 | 양 adapter에서 cycle wall P50 및 process CPU/cycle 평균 각각 paired 중앙 변화율 ≤+10%; null이면 미달 |

사전 기준선의 WARP Settings process CPU/cycle P50은 Windows CPU tick 양자화로 0이었다. 실제 후보 타이밍을 실행하기 전에 process CPU의 40 cycle 평균(총 CPU tick/40)을 선택했다. 이는 reset의 전체 CPU 비용을 포함하고 0/0 비교를 피한다.

7개 조건을 모두 만족하면 `adopt_opt_in`이며 미달하면 `not_adopted`, 4쌍 미만은 `diagnostic_only`. 실행 중 실패나 부족한 조건을 숨기거나 임계값을 수정하지 않는다. 실제 FPS, 전체 GPU 처리 또는 타 플랫폼 속도 비교가 아니다.

```powershell
python tools/compare_product_baseline.py --build-dir out/product --output out/settings-command-ab --candidate command --app settings --rounds 4 --cycles 40
python tools/compare_product_baseline.py --build-dir out/product --output out/game-command-ab --candidate command --app game --rounds 4 --cycles 40
python tools/compare_product_baseline.py --build-dir out/product --output out/media-command-smoke --candidate command --app media --rounds 1 --cycles 2
```

실제 제품 옵션: `--reuse-command-lists`. 수명 회귀: `gui_sdk_adapter_lifetime_tests.exe --warp-command-reuse` 및 `--hardware-command-reuse`.

## 실행 결과 — 2026-11-27

Windows 11 build 26300, Intel Core i7-14700K, GTX 1660 SUPER (621.01), WARP, MSVC Release, SDK pin `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`. 세 앱×두 adapter의 diagnostic 1쌍·2 cycle 및 mode별 validation-on correctness 12개 통과. 본 비교는 Settings/Game 각각 두 adapter×4쌍, mode별 correctness 8개 추가 통과. 동일 현재 binary SHA, exact adapter/header, 참조 지문, draw/scissor/upload/submission 및 나머지 후보 카운터를 raw에서 전부 확인했다. 이전 P10-01의 adapter ID와는 WARP 106983→106906, GTX 96614→96547로 구분하고 현재 인접 A/B만 성능 기준으로 삼았다.

본 비교 16쌍 · 7,680 Present · 423,905,280 검증 픽셀. media의 2쌍 smoke는 별도 diagnostic이며 성능 채택 통계에 포함하지 않는다.

| 앱/장치 | workload | recording P50 fresh→reuse (ms) | paired recording 변화 / 개선 pair | CPU frame P50 fresh→reuse (ms) | paired CPU P50 변화 / 개선 pair | CPU P95 | CPU P99 |
|---|---|---:|---:|---:|---:|---:|---:|
| game-hardware | editor_cycle | 0.9708 → 0.5446 | -43.79% / 4/4 | 1.5054 → 0.9925 | -34.06% / 4/4 | -32.49% | -33.94% |
| game-warp | editor_cycle | 0.1497 → 0.1724 | +10.31% / 0/4 | 0.4922 → 0.4252 | -16.29% / 4/4 | -21.12% | -18.17% |
| settings-hardware | popup_close | 1.0644 → 1.0335 | -2.27% / 4/4 | 1.6273 → 1.5518 | -4.00% / 3/4 | -6.80% | -17.51% |
| settings-hardware | popup_open | 1.0783 → 1.0252 | -3.73% / 3/4 | 1.6755 → 1.6211 | -1.84% / 2/4 | -12.18% | -13.14% |
| settings-hardware | steady | 1.0759 → 0.5362 | -50.06% / 4/4 | 1.6364 → 1.0683 | -33.62% / 4/4 | -36.90% | -52.25% |
| settings-warp | popup_close | 0.3675 → 0.4003 | +8.21% / 0/4 | 0.8755 → 0.9274 | +7.51% / 0/4 | +7.79% | -7.15% |
| settings-warp | popup_open | 0.3306 → 0.4012 | +17.88% / 0/4 | 0.9006 → 1.0022 | +11.68% / 0/4 | +9.70% | +26.62% |
| settings-warp | steady | 0.3223 → 0.2453 | -25.66% / 4/4 | 0.8025 → 0.7728 | -4.55% / 3/4 | -4.54% | -12.30% |

절대값은 per-round P50 중앙값이며 변화는 paired 상대 변화율의 중앙값이다. 음수는 감소. completion wait/GPU pass 등 전체 분포는 raw·summary에 보존했다.

| 앱/장치 | 전체 cycle 목록 신규 fresh→reuse | 실제 cache 재사용 | native peak delta | PrivateUsage peak delta (MiB) | cycle wall P50 변화 | process CPU/cycle 평균 변화 |
|---|---:|---:|---:|---:|---:|---:|
| game-hardware | 3,360 → 1,391 | 1,969 (57.62~60.12%) | +1 / 64KiB | -1.02~1.23 | -34.85% | -27.95% |
| game-warp | 3,360 → 1,432 | 1,928 (57.26~57.50%) | +1 / 64KiB | -0.27~1.67 | -0.10% | +23.57% |
| settings-hardware | 960 → 0 | 960 (100.00~100.00%) | +1 / 64KiB | -0.16~1.18 | -34.20% | -33.40% |
| settings-warp | 960 → 0 | 960 (100.00~100.00%) | +1 / 64KiB | -0.59~3.27 | -0.52% | -27.55% |

모든 pair의 실제 drained native delta는 1개·65,536 bytes, cache slot은 1. Game의 cycle 누계에는 UI Present 이외의 depth/viewport 기록도 포함된다.

| 앱 | 채택 판정 | 충족 | 미달 기준 |
|---|---|---:|---|
| settings | `not_adopted` | 4/7 | gtx_record_all_workloads, gtx_cpu_improves, warp_cpu_no_regression |
| game | `not_adopted` | 6/7 | whole_cycle_cost |
| media | `diagnostic_only` | — | 기존 USER gate로 본 4쌍 미실행 |

Settings는 steady에서 큰 감소(GTX record/CPU)가 있었지만 popup-open/close의 15% recording 및 2/3 workload 5% CPU 기준을 충족하지 못했고 WARP popup-open CPU 후퇴가 10% 한계를 넘었다. Game은 GTX recording·CPU 개선과 실제 50% 이상 재사용을 충족했지만 WARP 전체 process CPU/cycle 평균 paired 중앙 변화율이 +23.57%로 +10% 상한을 넘었다. Game의 cycle wall은 거의 동일하나 전체 CPU 비용은 미달이다. 비용의 다른 단계 이동 및 CPU 변동을 무시하지 않고 **두 앱 모두 미채택**한다. 구현은 실험 opt-in 옵션으로만 남기고 기본 및 앞선 채택 옵션은 변경하지 않는다. 임계값 변경/성공까지 재시도하지 않았다.

Media는 두 adapter 각각 한 쌍의 짧은 비교로 correctness 및 receipt를 확인했으나 기존 장시간 USER gate 실패와 보류를 대체하지 않는다.

[실행 원자료·사전 정책·source/evidence SHA](../benchmarks/results/phase10/2026-11-27/command-reuse-01/manifest.json). GraphicsSDK·Sandbox 수정 없음.

## 회귀 검증

- WARP validation-off 2,608,384 pixels 및 GTX validation-on 2,457,856 pixels. in-flight 4개 역순 readback, queue_full, 24개 steady 재사용, 미회수·discarded 타이밍 ticket, 동기 timing, surface resize/retire/detach, viewport upload·depth 혼합, 기존 3개 opt-in 조합을 검증했다. WARP에서 device recovery·새 generation까지 확인했다. GPU 사용 종료 후 비공개 query readback 64KiB만 보유했다.
- 초기 WARP 복구는 reference device가 살아 있던 조건에서 생성 실패(-2005270523), 초기 GTX 조합은 두 번째 신규 글리프 atlas upload를 steady로 오인해 실패했다. 독립 reference를 해제하고 두 글리프 warmup 뒤 steady의 정확한 카운터를 검사하도록 test fixture를 수정했다. 후보 구현/수용 임계값은 수정하지 않았으며 초기 실패와 test patch를 별도 보존했다.
- Python product baseline 8/8, comparison 5/5.
- 전체 Release CTest(GXML 포함): 118/118 통과 (실패/오류/중지/건너뜀 합계 0).
- 설치 Core-only Media: 2/2 통과 (실패/오류/중지/건너뜀 합계 0).
- 설치 Core-only Game: 4/4 통과 (실패/오류/중지/건너뜀 합계 0).
- ASan 집중 CTest: 14/14 통과 (실패/오류/중지/건너뜀 합계 0).

P10-02의 세 번째 후보 평가는 종료(미채택). P10-02 전체는 독립 batching·layout/cache 후보와 플랫폼/제품 수용이 남아 **진행중**이다.
