# P10-02 두 번째 최적화 후보 — fence 기반 Upload Buffer 재사용

[제품 기준선](PRODUCT_BASELINE.md) 및 [첫 합성 타깃 후보](COMPOSITION_TARGET_REUSE.md)와 독립적으로, staging buffer를 매번 생성하는 경로를 검토한다. 합성 타깃 재사용은 끄고 명령 목록·layout·shader·draw count 및 SDK pin을 유지한다.

## 구현과 안전 조건

- `Options::reuse_upload_buffers`는 기본 `false`다. 동일 byte size별 한 버퍼만 캐시하며, 해당 버퍼의 제출 fence가 완료되고 현재 기록 배치에 예약되지 않은 경우에만 다시 쓴다. 사용 중인 동일 크기의 버퍼는 기다리지 않고 신규 transient 경로를 이용한다.
- 보유 한도는 16개 및 명목 16MiB. 다른 크기는 완료된 idle 슬롯만 교체하고, 새 생성 성공 전에는 기존 슬롯을 파괴하지 않는다. 초과 크기 및 빈 공간을 확보할 수 없는 경우 transient 경로로 처리한다. GPU가 사용하는 native 자원은 SDK 제출 배치가 유지한다.
- 제출 성공 시 해당 배치의 예약에 fence를 부여하며, 기록/제출 실패 시 예약 슬롯을 캐시에서 제거한다. 장치 복구 때 보유 버퍼와 generation별 카운터를 초기화한다. FrameStatistics의 생성/재사용 수는 해당 frame staging에 한정하고 resourceStatistics의 누계는 Viewport·3D staging도 포함한다.
- GPU 출력 texture 및 readback은 캐시 대상이 아니다. Upload heap의 geometry/3D vertex/index buffer는 GPU가 직접 읽고, texture staging은 copy의 원본으로 사용한다. 두 경로 모두 GPU 사용 완료 후에만 CPU가 다시 쓴다. 서로 다른 입력 픽셀·역순 readback·여러 in-flight 제출의 정합성을 검사한다.

## 사전 비교 정책

세 앱 × WARP/GTX에 대해 같은 Release executable, exact adapter, 참조 지문, viewport extent/DPI, 동일 SDK pin, 같은 draw/scissor/upload bytes/submission을 비교한다. 각 mode의 validation-on correctness를 먼저 확인하고, 8 warmup·40 cycle을 4쌍 AB/BA로 교차 실행한다. 성능 측정은 validation-off, Settings는 WM_PAINT, editor는 SDK profiled Present, GPU scope는 UI composition pass이다. 기존 고정 표면 workload를 유지하며 실제 surface-churn이나 다른 플랫폼을 대체하지 않는다.

| 조건 | 사전 기준 (앱별) |
|---|---|
| GTX upload P50 | 모든 workload 15% 이상 개선, 각 3/4쌍 이상 개선 |
| GTX CPU frame P50 | Settings 3개 중 2개 이상, editor 1개에서 5% 이상 개선 및 3/4쌍 이상 개선 |
| GTX CPU 후퇴 한계 | 모든 workload P50 10% 이하 |
| WARP CPU 후퇴 한계 | 모든 workload P50 10% 이하 및 P95 20% 이하 |
| 실제 staging 재사용 | 양 adapter의 모든 pair에서 측정 cycle 전체 요청의 50% 이상 |
| 메모리 비용 | 모든 pair에서 실제 native allocation peak 증가 >0 및 ≤18MiB, PrivateUsage peak 증가 ≤32MiB, 명목 보유 16개·16MiB 이하 |

6개 조건을 모두 만족하는 앱만 `adopt_opt_in`, 미달 앱은 `not_adopted`, 4쌍 미만은 `diagnostic_only`. 기본 동작은 결과에 관계없이 그대로 둔다. 평균 FPS나 GPU 전체 처리량으로 환산하지 않는다. 임계값은 결과에 맞춰 변경하지 않는다.

```powershell
python tools/compare_product_baseline.py --build-dir out/product --output out/upload-ab --candidate upload --app all --rounds 4 --cycles 40
```

실제 세 앱의 옵션 `--reuse-upload-buffers`는 비교와 선택적 시험을 위한 동일 구현 경로다. GPU 측정과 별도로 `gui_sdk_adapter_lifetime_tests.exe --warp-upload-reuse` 및 `--hardware-upload-reuse` 전용 회귀를 실행한다.

## 실행 결과 — 2026-11-27

Windows 11 build 26300, Intel Core i7-14700K, GTX 1660 SUPER (621.01), WARP, MSVC Release, SDK pin `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`. 먼저 1쌍·2 cycle smoke 6개 그룹과 mode별 correctness 12개가 통과했다. 본 실행도 각 mode별 correctness 12개가 통과했으며 각 그룹 4쌍·40 cycle을 시도했다. 아래는 완료된 pair만 집계한 결과다.

현재 각 adapter/앱 fresh/reuse의 executable SHA, 참조 지문, extent/DPI, adapter ID 및 고정 workload 카운터는 동일하다. 이전 P10-01과는 adapter LUID가 WARP 106983→106906, GTX 96614→96547로 달라 동일 실행으로 간주하지 않는다. 이 결과의 비교 대상은 현재 같은 바이너리의 인접 대조군이다.

완료된 20쌍 · 9,280 Present · 550,732,480 검증 픽셀. 미완료 pair의 성공 mode 및 실패 원자료는 보존하되 채택 통계에서 제외한다.

| 앱/장치 (완료/계획) | workload | upload P50 (ms) | paired upload P50 | CPU P50 (ms) | paired CPU P50 | CPU P95 | CPU P99 | recording P50 |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| game-hardware (4/4) | editor_cycle | 0.3926 → 0.0118 | -96.96% | 2.2980 → 1.5211 | -31.50% | -29.63% | -37.18% | -18.07% |
| game-warp (4/4) | editor_cycle | 0.3447 → 0.0102 | -96.99% | 0.8850 → 0.5454 | -38.07% | -35.16% | -48.28% | +2.43% |
| media-hardware (1/4) | editor_cycle | 0.3759 → 0.0137 | -96.36% | 2.1462 → 1.7315 | -19.32% | -15.68% | -29.79% | -3.27% |
| media-warp (3/4) | editor_cycle | 0.0688 → 0.0053 | -91.99% | 0.4158 → 0.3205 | -22.62% | -23.08% | -19.79% | -10.22% |
| settings-hardware (4/4) | popup_close | 0.3448 → 0.0112 | -96.75% | 2.9694 → 2.4685 | -14.08% | -18.93% | -18.86% | -5.58% |
| settings-hardware (4/4) | popup_open | 0.3494 → 0.0114 | -96.70% | 3.0729 → 2.5558 | -16.82% | -15.94% | -14.13% | -7.05% |
| settings-hardware (4/4) | steady | 0.3580 → 0.0109 | -96.92% | 2.8657 → 2.4979 | -15.19% | -6.03% | -18.37% | -1.70% |
| settings-warp (4/4) | popup_close | 0.0621 → 0.0054 | -91.25% | 0.8119 → 0.7434 | -6.64% | -0.10% | -6.08% | +5.85% |
| settings-warp (4/4) | popup_open | 0.0634 → 0.0055 | -91.03% | 0.8675 → 0.8176 | -4.90% | +0.88% | -6.84% | +7.41% |
| settings-warp (4/4) | steady | 0.0636 → 0.0050 | -92.60% | 0.8148 → 0.7583 | -5.71% | -15.50% | -22.61% | +6.33% |

절대값은 각 mode의 라운드 P50 중앙값, 상대값은 각 쌍의 변화율 중앙값이다. 음수는 감소. GPU pass 및 completion wait 등 다른 단계의 분포는 원자료에 있다.

| 앱/장치 | cycle staging 생성 fresh→reuse | cycle 실제 재사용 | 최대 보유 개수/명목 bytes | pair별 native peak 차이 (MiB) | PrivateUsage peak 차이 (MiB) |
|---|---:|---:|---:|---:|---:|
| game-hardware | 6,720 → 0 | 6,720 (100.00~100.00%) | 6/5,720 | 0.38~0.38 | -1.34~3.58 |
| game-warp | 6,720 → 0 | 6,720 (100.00~100.00%) | 6/5,720 | 0.38~0.38 | 0.29~1.50 |
| media-hardware | 1,000 → 0 | 1,000 (100.00~100.00%) | 3/32,744 | 0.19~0.19 | -2.04~-2.04 |
| media-warp | 3,000 → 0 | 3,000 (100.00~100.00%) | 3/32,744 | 0.19~0.19 | -2.08~0.67 |
| settings-hardware | 1,920 → 0 | 1,920 (100.00~100.00%) | 7/281,504 | 0.62~0.62 | -0.04~1.66 |
| settings-warp | 1,920 → 0 | 1,920 (100.00~100.00%) | 7/281,504 | 0.62~0.62 | -1.91~1.80 |

프레임별 생성·재사용 카운터와 cycle 전체 누계는 분리한다. 편집기는 Present 외 Viewport staging까지 포함한다.

| 앱 | 채택 판정 | 사전 정책 검증 / 미완료 이유 |
|---|---|---|
| settings | `adopt_opt_in` | 6/6 조건 통과 |
| game | `adopt_opt_in` | 6/6 조건 통과 |
| media | `blocked_incomplete_pair` | 양 adapter의 4쌍 완결 조건 미충족 |

### 미완료 원자료 및 해석

- Media/WARP pair-04 fresh(new allocation, exit=1), cycle 36의 마지막 정상 checkpoint 뒤 `GDI or USER handle count changed at a settled checkpoint`. Media/GTX pair-02 fresh도 cycle 33 뒤 동일 실패. 재사용 모드 성능이나 안전성의 실패라고 단정할 수 없으며, 실제 핸들 수가 출력되지 않아 증가/감소 원인도 결론 내리지 않는다.
- 실패한 쌍을 다시 시도하지 않았다. 독립 그룹만 계속 실행했으며, Media는 성공한 pair가 있더라도 4쌍×양 adapter의 사전 조건을 충족하지 않아 채택을 보류한다. 기존 handle 비교 기준은 그대로 유지한다.

[원자료·source/evidence SHA와 독립 replay 판정](../benchmarks/results/phase10/2026-11-27/upload-reuse-01/manifest.json). GraphicsSDK와 Sandbox는 수정하지 않았다.

## 회귀 검증

- WARP (validation off) 2,720,768 pixels와 GTX (validation on) 2,569,728 pixels를 독립 reference와 대조했다. 여러 in-flight 및 reverse readback, 22개 크기 교체, 16개/281,824 bytes 한도, stale surface ticket, Viewport 업로드의 상이한 데이터. WARP에서만 oversize 및 device recovery까지 검증했다.
- Python baseline 6/6 및 comparison 4/4 계약 통과.
- 전체 Release CTest: 115/116 통과 (실패/오류/중지/건너뜀 합계 1).
- 설치 Core-only Media: 2/2 통과 (실패/오류/중지/건너뜀 합계 0).
- 설치 Core-only Game: 4/4 통과 (실패/오류/중지/건너뜀 합계 0).
- ASan 집중 CTest: 12/12 통과 (실패/오류/중지/건너뜀 합계 0).
- GXML IR 독립 시간 초과 진단: 1/1 통과 (실패/오류/중지/건너뜀 합계 0).

전체 Release의 `gxml_ir_contracts`(timeout 102.18초)는 다른 테스트의 성공이나 독립 진단으로 덮어쓰지 않는다. 동일 바이너리·동일 timeout의 독립 진단에서는 6개 내부 검사 및 CTest 1/1(3.03초)이 통과했으나 원래 115/116 결과를 그대로 보존한다. 시간 초과는 재현되지 않았으며 원인 미확정이다.

기본값은 변경하지 않는다. Settings·Game은 opt-in 채택, Media는 실험 옵션으로만 유지한다. P10-02는 후속 command-list·lifetime·batching·layout/cache 및 전체 플랫폼/제품 수용이 남아 **진행중**이다.

후속 [Media GUI handle 원인 분리](MEDIA_GUI_HANDLE_DIAGNOSTIC.md): 실제 USER 변동 및 디코더만의 감소 재현. 이 문서의 기존 A/B 판정과 실패는 유지한다.
