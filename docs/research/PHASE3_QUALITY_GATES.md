# P3-04 필수 품질 게이트 심사 완료

Architecture, Product, Performance, Developer Experience의 필수 기준 23개를 설계와 구현으로 나눠 심사했다. Windows x64 MSVC 19.44 Release에서 현재 코드를 빌드해 최종 증거 검사 **25건**을 통과했다. 이 중 Release CTest는 15개다. 실험 범위의 구현 항목은 PASS 18개와 NOT TESTED 5개다. 네 제품 통합 게이트는 **BLOCKED**이며, 각 게이트에 필요한 선택 Core와 제품 수용 조건을 기록했다. [기준과 판정](../../fixtures/phase3-quality-gates.json) · [최종 실행 인덱스](../../benchmarks/results/phase3/2026-11-23/quality-gates-02/summary.json)

| 필수 게이트 | 설계 판정 | 실험 구현 요약 | 제품 통합 판정과 잔여 조건 |
|---|---|---|---|
| Architecture | BLOCKED | PASS. 독립 소유권·수명, 상태·레이아웃, ASan 수명과 SDK 패키지 경계를 확인했다. | BLOCKED. 선택 Core의 재진입·스레드 종료·ABI·확장 계약. |
| Product | BLOCKED | NOT TESTED. 세 화면·테마·고정 Editor·격리 IME/UIA는 PASS. | BLOCKED. 실제 한국어 IME·스크린 리더, 다중 창·docking과 외부 GPU Viewport. |
| Performance | BLOCKED | NOT TESTED. CPU 캐시/dirty 재생, D3D12 배치·timestamp·펜스와 WARP 복구는 PASS. | BLOCKED. 선택 경로의 대형 UI, 실제 표시·입력 지연·유휴와 전체 메모리. |
| Developer Experience | BLOCKED | NOT TESTED. 공통 API, 빌드 진단과 고정 Designer/Preview는 PASS. | BLOCKED. 독립 작성 시간, IDE·자동완성, 파일 감시를 포함한 제품 Hot Reload와 범용 Designer. |

실험 구현 요약은 각 항목 전체의 상태를 집계한다. FAIL이 우선하며 증거 의존성은 BLOCKED, 미실행은 NOT TESTED로 기록한다. 개별 PASS의 적용 범위와 후속 조건은 인덱스의 `criteria`에 있다. P3-04 심사를 완료했고, 최종 채택에는 네 제품 게이트의 수용이 필요하다. [집계 규칙](../../tools/phase3_quality_gates.py) · [집계 회귀 검사](../../tests/test_phase3_quality_gates.py)

## 이번 실행에서 확인한 근거

- **수명과 실패 복구.** 최초 ASan retained 실행에서 실패 주입 직후 노드의 강한 참조가 1개에서 2개로 늘었고, 이후 제거 뒤에도 lease가 만료되지 않았다. 중지 콜백과 이전 입력 거부는 정상 동작했다. 커밋의 예외 경로에서 준비 중인 참조와 새 구독을 해제한 뒤 예외를 전달하도록 수정했다. retained/immediate의 32·512 항목, 총 4개 프로세스를 같은 ASan 구성으로 검증했고 수명 검사를 모두 통과했다. MSVC는 심볼 없는 ASan 빌드에 디버그 정보를 추가하라는 경고를 냈다. 실험 범위는 독립 수명 실행이다. [최초 실패 인덱스](../../benchmarks/results/phase3/2026-11-23/quality-gates-01/summary.json) · [수정](../../prototypes/lifecycle-study/lifecycle.hpp)
- **SDK 의존성 분리.** SDK 렌더러를 켠 Release 빌드에서 `GraphicsUIResearch`를 설치했다. export와 설치 파일에서 SDK 참조가 발견되지 않았으며, `find_package(GraphicsSDK)`를 비활성화한 별도 소비자가 설치 헤더로 빌드·실행됐다. 고정 SDK 사본의 해시 30개가 실행 전후 동일했고 변조된 별도 사본은 구성 단계에서 거부됐다. [소비자 빌드](../../benchmarks/results/phase3/2026-11-23/quality-gates-02/consumer-build.json) · [최종 SDK 검증](../../benchmarks/results/phase3/2026-11-23/quality-gates-02/sdk-pin-after.json)
- **Windows 입력.** 포그라운드를 전환하지 않는 격리 desktop에서 공통 입력 6개와 Windows 7개 검사를 통과했다. 주입한 UTF-16 조합의 확정 값과 UIA의 role·name·value, 제거 후 fragment 무효화를 확인했다. [격리 입력 기록](../../benchmarks/results/phase3/2026-11-23/quality-gates-02/isolated-input.json)
- **D3D12.** 실제 GTX 1660 SUPER, 하드웨어 validation, WARP와 WARP 복구에서 25프레임의 전체 RGBA 픽셀 2,962,721개가 참조와 일치했다. validation 오류 0개와 펜스 뒤 자원 해제, WARP 제거·새 세대 복구를 확인했다. GPU 패스 timestamp와 hardware/WARP 메모리 budget 질의는 해당 프로세스 원문에 있다. [하드웨어 validation](../../benchmarks/results/phase3/2026-11-23/quality-gates-02/d3d12-validation.json) · [WARP 복구](../../benchmarks/results/phase3/2026-11-23/quality-gates-02/d3d12-recover-warp.json)
- **도구와 진단.** A~G 현행 매트릭스와 Designer 왕복·중첩 Preview를 다시 실행했다. 기존 C2 원자료의 60개 빌드·864프레임과 컴파일/부팅 거부를 재검증했다. [현재 CTest](../../benchmarks/results/phase3/2026-11-23/quality-gates-02/ctest-release.json) · [보관 C2 재검증](../../benchmarks/results/phase3/2026-11-23/quality-gates-02/c2-archive.json)

후속 P3-05는 이 심사의 미충족 조건을 반영해 핵심 설계와 채택 조건을 확정했다. G2는 **CONDITIONAL**, G3는 **BLOCKED**다. [핵심 ADR](../adr/README.md) · [로드맵 상세](../ROADMAP_STATUS.md#p3-04)

## 재현

MSVC x64 개발자 셸에서 CMake·Ninja와 잠금 검증을 통과한 SDK 사본을 사용한다. GPU와 입력 실행은 격리 환경에서 순서대로 실행된다.

```powershell
$build = "out/p3-quality-gates-new"
$asan = "out/p3-quality-gates-asan-new"
$sdk = ".deps/sdk-stable-verified"
$ninja = (Get-Command ninja).Source
$features = @("P3_MARKUP_STUDY", "CPP_BUILDER", "HYBRID", "COMPONENT_CHANGE", "LIFECYCLE_STUDY", "STATE_MODEL_STUDY", "PURE_LAYOUT_STUDY", "FLEX_LAYOUT_STUDY", "RENDERING_STUDY", "PLATFORM_INPUT_STUDY", "SDK_RENDERER_STUDY")
$options = $features | ForEach-Object { "-DGUI_BUILD_$_=ON" }
cmake -S . -B $build -G "Ninja Multi-Config" "-DCMAKE_MAKE_PROGRAM=$ninja" "-DGUI_SDK_SOURCE=$sdk" -DBUILD_TESTING=ON @options
$targets = @("gui_phase3_markup", "gui_phase3_designer", "gui_phase3_nested_editor", "gui_phase3_nested_builder", "gui_phase3_nested_hybrid", "gui_component_change_ast", "gui_component_change_builder", "gui_component_change_hybrid", "gui_dsl_component_tests", "gui_lifecycle_counts", "gui_lifecycle_timing", "gui_state_model_counts", "gui_state_model_timing", "gui_pure_layout_full_counts", "gui_pure_layout_full_timing", "gui_pure_layout_cached_counts", "gui_pure_layout_cached_timing", "gui_flex_layout_counts", "gui_flex_layout_timing", "gui_rendering_study_counts", "gui_rendering_study_timing", "gui_platform_input_study", "gui_sdk_renderer_study")
cmake --build $build --config Release --target @targets
cmake -S . -B $asan -G "Ninja Multi-Config" "-DCMAKE_MAKE_PROGRAM=$ninja" -DBUILD_TESTING=OFF -DGUI_BUILD_LIFECYCLE_STUDY=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON "-DCMAKE_CXX_FLAGS=/fsanitize=address" "-DCMAKE_EXE_LINKER_FLAGS=/INCREMENTAL:NO"
cmake --build $asan --config Release --target gui_lifecycle_counts
python tools/run_phase3_quality_gates.py --build $build --sdk $sdk --asan-build $asan --workspace out/p3-quality-gates-work-new --output out/p3-quality-gates-results-new --ninja $ninja --hardware
```
