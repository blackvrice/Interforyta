# P3-06 플랫폼·GraphicsSDK·개발 도구 ADR 검증

2026-11-24에 플랫폼과 텍스트 입력, GraphicsSDK 어댑터, Designer와 도구의 설계 경계를 결정했다. Windows x64 MSVC 19.44 Release에서 관련 구현을 새로 빌드하고 검증했다. **G2 CONDITIONAL · G3 BLOCKED**다. [ADR 0007~0009](../adr/README.md) · [실행 인덱스와 원자료 해시](../../benchmarks/results/phase3/2026-11-24/platform-tooling-adrs-01/summary.json)

| 검증 | 결과 | 적용 범위 |
|---|---|---|
| Release CTest | 10/10 통과 | DirectWrite Flex, 기존 DSL AOT 동등성·코드 생성·원본 위치·실행·증분 계약, Phase 3 공통 마크업·Designer·중첩 Editor |
| 격리 Windows 입력 | Core 6건, Windows 7건 통과 | User32 포커스·캡처, 주입한 IME 메시지와 UTF-16, 만료된 UIA 제공자 거부. 확정 텍스트는 `초기:한글🙂` |
| GraphicsSDK D3D12 | 하드웨어 6, WARP 6, 하드웨어 validation 6, WARP 복구 7프레임. 총 25프레임·2,962,721 RGBA 픽셀 | CPU 참조 픽셀 검사 통과, validation 오류 0건, WARP 재생성 확인. 모드별 대기 전 2개 제출과 해제 후 자원·대기 제출 0개 |
| 안정 SDK | 실행 전후 pin·빌드 입력 30개 해시 일치 | `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`, 공개 Surface와 SwapChain 헤더 확인 |

첫 신규 빌드에서 AOT 동등성 테스트가 생성 헤더 `authoring_source.hpp`를 찾지 못했다(MSVC C1083). 테스트 대상에 생성 의존성을 추가한 뒤 별도 빈 폴더에서 헤더 생성과 모든 대상 빌드에 성공했다. 실행 인덱스의 빌드 입력 manifest는 이 CMake 수정을 포함한다. [빌드 의존성](../../prototypes/declarative-dsl/CMakeLists.txt)

## 재현

검증한 SDK snapshot을 `tools/verify_sdk_snapshot.py`로 확인하고 MSVC x64 개발자 셸에서 CMake를 실행한다. 새 출력 경로를 지정하고 GPU 모드를 직렬로 실행한다.

```powershell
$build = 'out/p3-platform-adrs-repro'
$sdk = (Resolve-Path -LiteralPath .deps/sdk-stable-verified).Path
python tools/verify_sdk_snapshot.py $sdk
cmake -S . -B $build -G 'Ninja Multi-Config' "-DGUI_SDK_SOURCE=$sdk" `
  -DBUILD_TESTING=ON -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_P3_MARKUP_STUDY=ON `
  -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_FLEX_LAYOUT_STUDY=ON `
  -DGUI_BUILD_PLATFORM_INPUT_STUDY=ON -DGUI_BUILD_SDK_RENDERER_STUDY=ON
cmake --build $build --config Release --parallel 4 --target `
  gui_dsl_aot_tests gui_authoring_dsl_aot gui_aot_regeneration_probe `
  gui_phase3_markup gui_phase3_designer gui_phase3_nested_editor `
  gui_platform_input_study gui_flex_layout_counts gui_flex_layout_timing gui_sdk_renderer_study
ctest --test-dir $build -C Release --no-tests=error --output-on-failure `
  -R '^(dsl_aot_.*|aot_regeneration_.*|phase3_(markup|designer|nested_editor)_contracts|flex_layout_native_contracts)$'
python tools/verify_platform_input.py --executable "$build/Release/gui_platform_input_study.exe"
$renderer = "$build/prototypes/renderer-adapter/Release/gui_sdk_renderer_study.exe"
python tools/verify_sdk_renderer.py --executable $renderer --mode hardware --expect-builder --memory-budget
foreach ($mode in @('warp', 'validation', 'recover-warp')) {
  python tools/verify_sdk_renderer.py --executable $renderer --mode $mode --expect-builder
}
python tools/verify_sdk_snapshot.py $sdk
```

## 후속 검증

P3-07 최소 예제에서 Settings의 텍스트 세션과 typed 진단, Dashboard의 증분 의존성, Editor Shell의 중첩 편집·Preview 복구와 화면 밖 Viewport 합성을 확인한다. 실제 한국어 IME 후보창과 스크린 리더, 창 표시와 하드웨어 손실, Linux Vulkan·macOS Metal, IDE 및 상주 Preview, 선택 XML/CSS의 배포 AOT는 각각의 수용 근거가 필요하다. [설계 기준선 초안](../PHASE3_DESIGN_BASELINE_DRAFT.md)
