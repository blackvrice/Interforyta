# Phase 3 중첩 Editor와 공유 스타일 편집

P3-01과 P3-06의 `p3-nested-editor-style-v1`은 같은 Inspector 행을 재사용하는 카드 두 개를 XML + CSS와 typed C++에서 실행한다. 행 정의의 접두사를 `Selected: `에서 `Inspect: `로 바꾸고 공유 레이아웃을 224×32에서 272×40으로 수정했다. Windows x64 MSVC 19.44 Release에서 화면을 열지 않고 검증했다. [등록 입력](../../fixtures/phase3-nested-editor.json) · [실행 원자료와 해시](../../benchmarks/results/phase3/2026-11-23/nested-editor-style-01/summary.json)

| 확인 항목 | 실행 결과 |
|---|---|
| 정의·스타일 전파 | 정의만 변경, 스타일만 변경, 둘을 함께 변경하는 세 경우 모두 `editor.scene.selection`과 `editor.preview.selection`의 결과만 달라졌다. 공유 CSS 변경은 생성 DSL의 한 줄을 바꿨다. 카드 제목·Viewport·버튼 등 여섯 노드의 전체 결과와 Stable ID 8개가 유지됐다. |
| Preview 교체·상태 | 두 경로의 초기·선택·편집·복구 프레임 14개를 독립 기대값과 비교했다. 세 번의 정상 편집에서 `Camera` 선택을 유지했다. 복구를 포함한 성공 교체 네 건마다 이전 입력 핸들이 만료됐다. |
| 거부·복구 | 너비 0인 후보를 프레임 평가에서 `E_LAYOUT`으로 거부했다. XML은 CSS 규칙과 `InspectorCard → InspectorRow`의 원본 XML 호출 위치를, C++은 레이아웃 평가 지점과 같은 두 호출 지점을 기록했다. 거부 직후 마지막 유효 프레임이 유지됐다. 기존 버튼 핸들로 `Scene`을 선택하고, 행 크기를 복원한 다음 Preview에서도 그 선택과 수정된 접두사를 확인했다. |
| 증분 빌드 | 격리된 소스 사본에서 XML과 CSS를 함께 고쳤을 때 Ninja 작업이 0건이었다. 실제 C++ 속성 파일의 편집과 복원에서는 각각 속성 오브젝트 한 개를 컴파일하고 Preview 실행 파일 한 개를 링크했다. Preview 호스트 오브젝트와 공유 입력 파일은 유지됐다. 다시 실행한 C++ Preview의 기준·편집·복원 프레임 3개가 기대값과 일치했다. |

XML은 기존 DSL 컴포넌트·공유 클래스 변환 경로를 쓰고 C++은 typed 행 스타일과 중첩 함수로 같은 프레임을 만든다. Preview는 후보 세션을 평가하고 ID·역할을 검증한 뒤 교체한다. 변경 영향은 전체 노드·paint 기록의 차이와 Ninja 작업으로 검증했다. 프레임 전체를 재평가하는 실험이며, 세부 레이아웃 캐시, 사용자 소스 왕복, 테마·에셋 전파와 성능 분포는 후속 범위다. [XML 문서](../../prototypes/phase3-markup/editor_nested.xml) · [C++ Preview](../../prototypes/phase3-markup/nested_editor.cpp)

후속 공통 실험은 같은 변경과 오류 복구를 A~G에 적용해 P3-01을 완료했다. P3-06은 테마·에셋과 IDE·소비자 어댑터 증거가 남아 있다. G3는 **BLOCKED**다. [P3-01 완료 근거](PHASE3_AUTHORING_MATRIX.md)

## 재현

MSVC x64 개발자 셸에서 실행한다. Phase 3와 DSL 회귀 CTest 7개가 모두 통과했다. 마지막 명령은 `out`의 새 소스 사본에서 빌드 영향까지 확인하고 별도 경로에 원자료를 기록한다.

```powershell
cmake -S . -B out/phase3-nested-new -G "Ninja Multi-Config" -DBUILD_TESTING=ON -DGUI_BUILD_P3_MARKUP_STUDY=ON
cmake --build out/phase3-nested-new --config Release --target gui_phase3_markup gui_phase3_designer gui_phase3_nested_editor gui_dsl_component_tests gui_declarative_dsl_tests
ctest --test-dir out/phase3-nested-new -C Release -R '^(phase3_|dsl_named_component_contracts$|declarative_dsl_)' --output-on-failure
python tools/run_phase3_nested_editor.py --executable out/phase3-nested-new/prototypes/phase3-markup/Release/gui_phase3_nested_editor.exe --output out/phase3-nested-results-new --build-workspace out/phase3-nested-audit-new --ninja (Get-Command ninja).Source
```
