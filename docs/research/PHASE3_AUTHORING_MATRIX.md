# P3-01 작성 후보 공통 검증 완료

Windows x64 MSVC 19.44 Release에서 후보 A~G에 같은 입력, 화면 기록 기대값과 오류 조건을 적용했다. 등록한 최소 범위는 Settings의 입력·Save, Dashboard의 재사용 카드와 목록 수명, 고정 Editor Shell의 중첩 Inspector다. 모든 실행은 화면을 열지 않는 노드·paint 기록을 사용한다. [실험 등록](../../fixtures/phase3-authoring-matrix.json) · [새 결과와 원자료 해시](../../benchmarks/results/phase3/2026-11-23/authoring-matrix-01/summary.json)

| 후보 | Editor 실행 경로 | 잘못된 너비의 진단 | 결합 편집 / 오류 거부 중앙값 |
|---|---|---|---:|
| A C++ Builder | 독립 Builder View, C++ 속성 | Builder의 잘못된 bounds 메시지 | 11.60 / 41.80 µs |
| B 선언형 DSL | 직접 작성한 DSL을 네이티브 해석 | DSL 원본 줄과 중첩 호출 두 곳 | 172.70 / 189.60 µs |
| C C++ + 외부 Style | 독립 Hybrid View와 `.gstyle` 파서 | `E_STYLE_RANGE`와 외부 metric 줄 | 149.60 / 148.90 µs |
| D XML + C++ | 인라인 레이아웃을 포함한 XML을 DSL로 변환 | XML 원본 줄과 중첩 호출 두 곳 | 139.50 / 177.10 µs |
| E XML + CSS + C++ | 공유 CSS 클래스와 XML을 DSL로 변환 | CSS 규칙 줄과 XML 호출 두 곳 | 302.00 / 422.00 µs |
| F HTML-like + CSS | HTML-like 전용 파서와 동일 CSS 규칙 | CSS 규칙 줄과 HTML-like 호출 두 곳 | 135.90 / 179.20 µs |
| G typed C++ + 선언형 | XML/CSS와 typed C++ 후보를 같은 세션 경계에서 교체 | CSS 규칙 줄과 XML 호출 두 곳 | 15.90 / 187.30 µs |

세 라운드에서 모든 후보는 **중첩 Editor 프레임 147개**를 같은 독립 기대값에 맞췄다. 정의·공유 레이아웃·결합 편집은 같은 두 Inspector 행을 바꿨고, Stable ID 8개와 선택을 보존했다. 너비 0인 후보 21건은 기존 프레임을 유지한 채 거부됐다. 기존 입력으로 `Scene`을 선택한 뒤 복구했고, 이전 Preview의 입력 핸들 84개가 만료됐다. G의 결합 편집과 복구는 typed C++을 실행했고, 스타일 편집과 오류는 선언형 경로에서 실행했다.

별도로 **Settings·Dashboard 프레임 342개**와 고정 Editor 보조 프레임 32개를 검증했다. 모든 후보에서 Dashboard 목록의 같은 카드 4개가 역순으로 돌아갔고, 오류 화면에서 제거됐다가 Retry 후 같은 키와 순서로 복구됐다. A~C는 독립 C2 바이너리의 기준 실행을 사용했다. D~G는 변경·잘못된 바인딩·복구·원복까지 다시 실행했고, 추가 오류 4건이 원본 마크업 위치와 함께 거부됐다. A~C의 소스 편집·컴파일·실행 복구 비용은 기존 C2에서 측정했으며 이번에 60개 빌드·864개 프레임 원자료를 재검증했다. [C2 보고서와 원자료](CONTROLLED_CHANGE_REPORT.md)

표는 후보 준비부터 유효 프레임 교체 또는 오류 반환까지의 세 표본 중앙값이다. B·D·E·F는 준비된 DSL 읽기·파싱·평가를 포함하고, C는 외부 스타일 파일 로드를 포함한다. typed 경로는 빌드된 변경 값을 사용한다. XML·HTML-like의 하향 변환 경과와 전체 프로세스 경과는 원자료에 있다. 소스 재빌드·저장 경로의 실제 비용은 C2와 별도 Editor 실험에 보관했다. 이 실행으로 확인한 값은 편집 적용 경과이며, 독립 작성자의 작업 시간·실제 GPU/표시 지연·최종 순위는 후속 작업 범위다. [저장부터 Preview까지의 증분 비교](PHASE3_EDITOR_INCREMENTAL.md) · [중첩 실험의 빌드 영향](PHASE3_NESTED_EDITOR_STYLE.md)

**P3-01 완료.** P3-02에서는 이 실행의 공통 API·편집 근거를 인용했고, 새 CPU 갱신 측정과 결측 사유를 등록했다. G2는 **CONDITIONAL**, G3는 **BLOCKED**다. [P3-02 평가](PHASE3_EVIDENCE_ASSESSMENT.md) · [로드맵 상세](../ROADMAP_STATUS.md#p3-01)

## 재현

MSVC x64 개발자 셸에서 실행한다. 이번 실행은 공통 매트릭스와 관련 Release 회귀 CTest 15개를 통과했다.

```powershell
$build = "out/p3-authoring-matrix-new"
cmake -S . -B $build -G "Ninja Multi-Config" -DBUILD_TESTING=ON -DGUI_BUILD_P3_MARKUP_STUDY=ON -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_HYBRID=ON -DGUI_BUILD_COMPONENT_CHANGE=ON
cmake --build $build --config Release --target gui_phase3_markup gui_phase3_designer gui_phase3_nested_editor gui_phase3_nested_builder gui_phase3_nested_hybrid gui_dsl_component_tests gui_declarative_dsl_tests gui_cpp_builder_tests gui_hybrid_tests gui_hybrid_component_style_tests gui_authoring_hybrid_cpp_style gui_component_change_ast gui_component_change_builder gui_component_change_hybrid
ctest --test-dir $build -C Release -R '^(phase3_|controlled_change_tool_contracts$|cpp_builder_|declarative_dsl_|dsl_named_component_|hybrid_(engine_style|recording|tool|component_style))' --output-on-failure
$p = "$build/prototypes"
python tools/run_phase3_authoring_matrix.py --builder "$p/phase3-markup/Release/gui_phase3_nested_builder.exe" --hybrid "$p/phase3-markup/Release/gui_phase3_nested_hybrid.exe" --nested "$p/phase3-markup/Release/gui_phase3_nested_editor.exe" --markup "$p/phase3-markup/Release/gui_phase3_markup.exe" --c2-builder "$p/cpp-builder/Release/gui_component_change_builder.exe" --c2-dsl "$p/declarative-dsl/Release/gui_component_change_ast.exe" --c2-hybrid "$p/hybrid-cpp-style/Release/gui_component_change_hybrid.exe" --output out/p3-authoring-matrix-results-new
python tools/verify_controlled_change.py benchmarks/results/authoring-prototypes/2026-11-18/controlled-c2-trial-01
```
