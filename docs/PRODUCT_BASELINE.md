# P10-01 Windows 제품 성능 기준선

실제 Core/SDK 제품 예제의 **정확성 선행** 기준선이다. 기존 후보 비교·프로파일러 비용 실험·P9-06 표면 변동 수용과 분리한다. P7 플랫폼 및 P9 전체 gate가 미완료이므로 Windows 측정 범위에서 독립적으로 진행한다.

## Workload와 측정 경계

| 앱 | 실제 사용 과제 | 측정 프레임 범위 | 픽셀 및 기능 판정 |
|---|---|---|---|
| Settings | 동일 화면 재페인트, 언어 popup 열기/닫기 | WM_PAINT + Settings update/layout/display list, SDK native Present CPU 단계 | unprofiled 정상/팝업 참조와 전체 픽셀 대조, 레이아웃 rebuild/reuse |
| Media | clip 이동/복원, H.264 스크럽과 역순 readback, 효과, 믹서, 동일 extent Dock 복원 | 각 SDK profiled Present의 CPU 단계 | 실제 H.264 기준 색·방향·시간, 두 프레임 역순 회수, 효과, 모델 복원, unprofiled 최종 픽셀 동일 |
| Game | Node Graph·scene 편집, pick·카메라·실제 D32 viewport, 동일 extent Dock 복원 | 각 SDK profiled Present의 CPU 단계 | 실제 scene 픽셀·그래프 입력 독립성·모델·배치 복원, unprofiled 최종 픽셀 동일 |

GPU는 UI 합성 pass timestamp이며 decode, D32 scene prepass, GPU upload 앞 구간, 실제 화면 표시 지연을 포함하지 않는다. CPU frame wall은 Settings의 WM_PAINT와 편집기의 native Present 준비~호출 범위로 서로 다르다. GPU 샘플을 즉시 회수하는 opt-in 직렬 측정이고, completion wait는 frame 시간과 따로 기록한다. Cycle wall에는 입력·해독/3D 장면 재구성·픽셀 readback 검증·샘플 대기가 포함되며 표시 FPS나 일반 사용자 latency로 해석하지 않는다. 일반 제품 Present 경로는 변경하지 않았다.

Process PrivateUsage/WorkingSet과 SDK resource allocation bytes는 서로 다른 값이다. GPU residency/VRAM 전체를 뜻하지 않는다. Warmup 이후 동일 상태의 drained checkpoint를 매 cycle에서 기록한다. 프로세스 CPU 시간은 CPU tick 차이로 집계한다. 후속 editor receipt는 `gui_handles_sampled: true` 및 각 checkpoint의 `gdi_handles/user_handles`를 기록하고 초기와 정확한 일치를 검증한다. [GUI handle 진단](MEDIA_GUI_HANDLE_DIAGNOSTIC.md)

## 재현 및 분석

```powershell
cmake --build out/product-baseline --config Release --target gui_sdk_settings gui_media_editor_win32 gui_game_editor_win32
python tools/run_product_baseline.py --build-dir out/product-baseline --output out/product-baseline-run-01
```

WARP와 물리 GPU를 직렬 실행한다. 각각 앱의 실제 verification mode를 validation-on으로 독립 프로세스에서 실행해 correctness 통과를 확인한 뒤, 같은 실행 파일과 adapter의 validation-off Release 측정을 새 프로세스 3라운드×40 cycle(라운드별 warmup 8회) 실시한다. 소스·binary·SDK·adapter ID, 화면 extent/DPI와 정상/팝업/복원 이미지의 FNV-1a RGBA 지문을 기록한다. Pixel acceptance는 지문만이 아니라 C++의 실제 픽셀/수명 검증이다. Round header identity가 동일해야 한다.

원자료 집계는 nearest-rank P50/P95/P99, 평균, 모집단 분산과 표준편차를 기록한다. Settings의 steady/layout 작업을 각각 분리한다. GPU 미지원 및 해당 앱에서 계측하지 않은 update/layout/display-list 구간은 `null`로 유지한다. 실제 실행 범위를 넘어 Qt/Slint/다른 플랫폼의 성능 우위를 주장하지 않는다.

## 실행 결과 — 2026-11-26

Windows 11 build 26300, Intel Core i7-14700K(28 logical CPUs), MSVC 19.44 Release, NVIDIA GTX 1660 SUPER driver 621.01 및 WARP. 고정 GraphicsSDK pin `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`, fingerprint `f087dfc25690055367ae4df0fbb8d3b9533b348522ce3450e5d20997d0416f5d`. 세 앱의 두 adapter correctness 6/6(정상 validation 오류 0), 독립 측정 18/18(4,080 Present·254,084,880 대조 픽셀)을 확인했다. Settings 520×236, Media 465×303, Game 648×454, 각 96 DPI. 아래 숫자는 측정 프레임을 라운드별 조건 동일성 확인 후 합친 분포다.

| 앱 / 장치 | 작업 | 표본 | CPU P50/P95/P99 (ms) | CPU 표준편차 (ms) | GPU pass P50/P95/P99 (ms) | 완료 대기 P50 (ms) |
|---|---|---:|---:|---:|---:|---:|
| settings-warp | popup_close | 120 | 1.895 / 2.912 / 3.444 | 0.588 | 1.667 / 2.581 / 3.498 | 8.624 |
| settings-warp | popup_open | 120 | 2.080 / 3.163 / 3.333 | 0.549 | 1.709 / 2.626 / 3.621 | 8.290 |
| settings-warp | steady | 120 | 1.840 / 2.996 / 6.114 | 0.874 | 1.609 / 2.769 / 3.900 | 8.553 |
| media-warp | editor_cycle | 600 | 0.844 / 1.461 / 2.785 | 0.415 | 0.404 / 1.107 / 1.894 | 14.015 |
| game-warp | editor_cycle | 1,080 | 0.836 / 1.744 / 3.406 | 0.865 | 0.848 / 2.797 / 3.768 | 13.551 |
| settings-hardware | popup_close | 120 | 4.947 / 7.983 / 9.985 | 1.713 | 0.034 / 0.049 / 0.050 | 1.399 |
| settings-hardware | popup_open | 120 | 5.142 / 8.280 / 13.166 | 1.943 | 0.039 / 0.054 / 0.056 | 1.347 |
| settings-hardware | steady | 120 | 4.948 / 9.603 / 12.036 | 1.869 | 0.034 / 0.047 / 0.050 | 1.385 |
| media-hardware | editor_cycle | 600 | 1.865 / 3.969 / 7.522 | 1.253 | 0.033 / 0.064 / 0.086 | 10.070 |
| game-hardware | editor_cycle | 1,080 | 1.474 / 2.545 / 3.471 | 0.564 | 0.012 / 0.041 / 0.069 | 0.452 |

라운드별 모든 phase·모집단 분산·process CPU tick/step·memory 원자료는 아래 manifest에 있다. 같은 adapter의 세 라운드에서 모든 참조 지문과 extent가 일치했다. Settings 및 Game은 두 adapter 사이 참조 지문도 동일했다. Media는 WARP와 GTX의 참조 지문이 달랐고, 각 adapter의 정상 픽셀 fixture 판정과 해당 adapter의 unprofiled 복원 이미지 전체 일치는 통과했다. 따라서 서로 다른 adapter의 Media 픽셀을 완전 일치로 표현하지 않는다.

| 앱 / 장치 | 라운드별 cycle wall P50 범위(ms) | 초기/최고/최종 PrivateUsage 범위(MiB) | native resource allocation bytes (모든 checkpoint) |
|---|---:|---:|---:|
| settings-warp | 46.08~47.90 | 21.19~23.38 / 22.65~23.38 / 18.09~19.16 | 1,376,256 |
| media-warp | 253.41~261.15 | 22.14~22.79 / 22.82~23.85 / 22.14~23.15 | 1,245,184 |
| game-warp | 140.73~142.45 | 21.77~22.38 / 22.23~22.71 / 21.12~21.45 | 7,602,176 |
| settings-hardware | 39.09~47.82 | 94.62~97.07 / 96.04~97.54 / 94.65~96.77 | 1,507,328 |
| media-hardware | 218.28~219.69 | 99.99~101.57 / 99.99~102.97 / 99.88~100.77 | 1,376,256 |
| game-hardware | 48.19~52.89 | 97.09~97.98 / 97.58~98.75 / 97.58~98.75 | 8,585,216 |

### 실제 병목 후보와 후속 기준

GTX에서 SDK CPU 단계 중앙값 중 command recording이 가장 컸다(Settings steady 3.341ms, Media 1.245ms, Game 0.992ms). 이는 다음 후보로 명령 기록/업로드 자원 재사용·batching을 분리 측정할 근거다. GPU 합성 pass P50은 각각 0.034ms, 0.033ms, 0.012ms이나 표시 지연이나 전체 3D/디코딩 GPU 시간을 뜻하지 않는다. Media cycle wall에는 decode worker와 메시지·readback 검증·timing completion wait가 포함되므로 이를 특정 단독 병목으로 단정하지 않는다. 다음 P10-02에서는 같은 프로파일·참조 지문·동일 adapter/runtime을 사용하고 최적화 없는 대조 및 실패도 기록해야 한다. 현재 자료는 Windows 제품 예제 계측 범위이며 G9 또는 G10을 통과 처리하지 않는다.

[기준선 원자료](../benchmarks/results/phase10/2026-11-26/product-baseline-01/baseline/summary.json) · [소스와 증거 manifest](../benchmarks/results/phase10/2026-11-26/product-baseline-01/manifest.json). 초기 Settings 테마 작업은 레이아웃 재구성 assertion에 실패했다. 팝업 작업으로 명시적으로 전환했다. 초기 Game 실행기 판정은 두 정상 JSON receipt의 형태를 잘못 가정해 중단됐다. 그래프와 3D를 각각 검사하는 새 계약으로 수정했다. 탐색 실패 원자료도 별도 보존한다.

## 회귀 검증과 상태

- 전체 Release CTest **113/113**(73.81초, 실패/건너뜀 0).
- 설치 Core-only 독립 Media 2/2·Game 4/4 통과.
- 기본 MSVC AddressSanitizer RelWithDebInfo의 baseline smoke·기능 확인·수집기 계약 7/7 통과. ASan 시간 수치는 Release 성능 기준선에 넣지 않는다.

Windows 기준선 작업 집합 구축은 완료했다. P10-01 자체는 **진행중**으로 유지한다. 이전 플랫폼과 P9-06 전체 correctness gate, 다른 대상 플랫폼의 제품 workload가 남았기 때문이다.
