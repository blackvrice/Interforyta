# Phase 3 독립 검토와 품질 게이트

G2는 **CONDITIONAL**이다. P3-01의 A~G 공통 과제는 완료했다. 최종 선택에 필요한 평가 조건과 제품 기능 검증은 아래 작업별 상태에 기록한다. [G2 판정](G2_REVIEW.md) · [P3-01 공통 검증](PHASE3_AUTHORING_MATRIX.md)

## P3-01 작성 방식과 같은 과제

| 후보 | 실행·측정 근거 | 장점과 비용 | 검증이 남은 항목 |
|---|---|---|---|
| A C++ Builder | 독립 엔진, C2·동적 목록·중첩 수명 및 공통 Editor 검증 | C++ 타입·IDE·제어를 활용한다. 공통 오류에서 bounds 메시지를 반환했다. | 편집 스키마 노출, 독립 작성 시간, 진단 위치 연결 |
| B 선언형 DSL | 독립 AST/AOT의 C2와 직접 작성 DSL의 공통 Editor | 타입 진단과 생성 경로를 운영한다. 오류에 선언과 호출 위치가 포함됐다. | 도구 교차 편집, 대규모 소스·리빌드 |
| C C++ + 외부 스타일 | 독립 typed 모델, C2·동적 목록과 공통 Editor 및 외부 metric 진단 | 코드·스타일을 분리한다. 같은 변경이 두 파일에 걸칠 수 있다. | 공통 Designer 편집, 일반 선택자·토큰 계약 |
| D XML + C++ | 같은 실행기의 설정·대시보드·최소 Editor Shell, C2·오류·복구 | 구조와 고정 ID가 명시적이다. XML 속성의 DSL 표현과 네이티브 타입 진단을 연결해야 한다. | 독립 엔진과 최종 소비자 API, AOT·증분 |
| E XML + CSS + C++ | D 범위와 외부 배치·두 테마 텍스트 색 적용 | 스타일 파일만 바꿔 출력에 반영할 수 있다. 선택자·우선순위와 위치 매핑 비용은 등록한 CSS 부분집합을 넘어 확대된다. | 다중 클래스·특이성·상태 스타일·Designer 왕복 |
| F HTML-like + CSS | HTML 파서의 속성·void input, E와 같은 렌더 기록 | 익숙한 태그 문법으로 같은 호스트에 진입한다. 지원 범위와 DOM·웹 CSS의 기대 차이를 다뤄야 한다. | 웹 호환성·브라우저 엔진 없는 확장 비용 |
| G 선택적 Builder + 선언형 | 고정 Editor 편집 왕복, 중첩 Editor의 typed C++·XML 교체와 Settings/Dashboard 전체 C2 변경·오류·복구 | 같은 세션 경계에서 Stable ID와 선택을 보존했다. 등록 오류에서 이전 유효 화면을 유지했다. | 사용자 소스 소유권과 통합 빌드·Hot Reload |

A~C의 독립 엔진 비교는 기존 기록과 새 CTest를 사용했다. D~F는 같은 네이티브 C++ DSL 실행기로 내리는 프런트엔드 연구다. 세 마크업 경로에서 기존 C2 Settings/Dashboard 18프레임과 고정 3-pane Editor Shell 2프레임을 공통으로 확인했다. C2는 동일한 버튼·카드 변경, 재사용 컴포넌트, 상태 바인딩, Stable ID 재정렬, 테마, 실패·복구를 포함한다. Editor는 실제 선택 명령과 Inspector 바인딩을 실행했다. D~F의 14개 성공 실행에서 **280프레임**, G의 혼합 실행에서 **20프레임**을 대조했다. 알려진 잘못된 바인딩 3회와 프런트엔드 부정 입력 5건을 거부했다. E·F의 별도 색 변경은 C++ 출력에 반영됐다. [등록 입력](../../fixtures/phase3-markup.json) · [정상·오류 실행과 비용](../../benchmarks/results/phase3/2026-11-23/review-01/markup-summary.json)

원자료에는 입력·생성 바이트, 변환 경과와 네이티브 프로세스 전체 경과가 있다. 변환 시계는 입력 편집·프로세스 시작과 분리된다. 프로세스 경과에는 DSL 읽기·파싱·검사·렌더 기록·종료가 포함된다. 사람이 작성·진단한 시간과 프레임별 런타임·메모리 비용은 이 비교에서 `null`이다. 서로 다른 실행 엔진이나 AOT 여부에 따라 달라지는 비용은 별도 실험에서 대조한다. [A~C의 빌드·진단](CONTROLLED_CHANGE_REPORT.md)

후속 Designer 실험에서 C++와 XML의 같은 Editor Shell을 편집하고 7프레임을 검증했다. 실패한 편집 5건은 개정·문서·이력을 보존했고, 실패한 Preview 후보 2건은 마지막 유효 프레임과 입력을 보존했다. 고정 Editor Shell에서 같은 편집과 복원을 각 경로 6회씩 수행해 증분 변경 비용을 기록했다. 후보 공통 디자인 과제의 관찰값을 수집한 뒤 점수에 반영한다. [Designer 실행 결과](PHASE3_DESIGNER_ROUNDTRIP.md) · [증분 변경 비교](PHASE3_EDITOR_INCREMENTAL.md)

중첩 Inspector에서는 두 인스턴스의 공유 레이아웃과 정의 편집, Stable ID·선택 유지, 중첩 호출 위치 진단 및 복구를 검증했다. 격리 빌드에서는 XML/CSS와 C++ 문서 속성의 변경 범위를 확인했다. [중첩 Editor 실행](PHASE3_NESTED_EDITOR_STYLE.md)

완료 실행은 A~G에 같은 중첩 Editor와 공통 목록 계약을 적용했다. 중첩 Editor 147프레임, Settings·Dashboard 342프레임, 오류 거부 25건, Release CTest 15개를 확인했다. P3-02에서 공통 API 동작과 자동 편집 적용 원자료를 재검증했다. [완료 기준과 원자료](PHASE3_AUTHORING_MATRIX.md) · [정량·정성 평가](PHASE3_EVIDENCE_ASSESSMENT.md)

## P3-02·03 계측 및 민감도 규칙

같은 과제·환경·실행 계약에 해당하는 원시 값과 근거·신뢰도·결측 사유를 먼저 확인한다. 전체 후보에서 비교 가능한 축에만 높은 값 우선 또는 낮은 값 우선의 min-max 정규화를 적용한다. 전체 값이 같으면 동일 점수로 기록한다. 차원에 결측이나 다른 조건이 있으면 그 축은 `null`이다. 합계 및 순위는 모든 축이 비교 가능한 경우 계산한다. [평가 사전 등록](../../fixtures/phase3-assessment-protocol.json) · [계산 도구](../../tools/phase3_assessment.py)

| 평가 축 | 비중 | 등록할 원시 증거와 현재 결측 | 신뢰도 |
|---|---:|---|---|
| 생산성 | 25% | A~G 자동 변경·복구 시간은 보조 근거다. 독립 참가자 공통 작업 시간은 `null`이다. | 자동 기록은 검증됨, 참가자 비교 미실행 |
| API | 20% | 입력·명령·바인딩·거부 후 복구의 공통 동작 검사 5/5씩. | 등록한 headless 동작 범위 |
| 런타임 | 20% | 동일 화면 밖 Editor의 선택 명령 이후 CPU 갱신 P95. 후보별 1,280표본. | 단일 호스트·고정 8노드 |
| 디자인 | 15% | 공통 배치·크기 변경·테마 기록과 일부 Designer 왕복을 확인했다. 전체 후보 주 지표는 `null`이다. | 등록한 렌더 기록과 Designer 문서 범위 |
| 유지보수 | 10% | 공통 복구·안정 ID를 확인했다. 전체 후보의 증분 의존성·호환성 주 지표는 `null`이다. | 공통 기능 검증과 독립 하위 연구 |
| 도구 | 10% | 진단과 Preview 복구는 측정했다. 전체 후보의 자동완성·IDE·작성 흐름 지표는 `null`이다. | 등록 진단·Preview에 한정 |

P3-02의 등록 결과는 42개 항목 중 API·런타임 14개를 정규화했고 나머지 28개에 결측 사유를 기록했다. P3-03은 기본과 ±5%p 이동 30가지에서 관측 순서, 651개 후보 쌍·시나리오의 결측 경계, 프로세스별 CPU 편차를 검증했다. 가중치 합은 각각 100%이며 전체 점수와 순위는 `null`을 유지했다. [평가 결과와 판단 근거](PHASE3_EVIDENCE_ASSESSMENT.md) · [가중치 민감도 분석](PHASE3_WEIGHT_SENSITIVITY.md)

## P3-04 필수 품질 게이트

| 게이트 | 설계 검토 | 실험 구현 종합 | 제품 통합 판정과 필요한 증거 |
|---|---|---|---|
| Architecture | BLOCKED | PASS — 독립 수명 ASan·상태·레이아웃·설치 패키지 | BLOCKED — 선택 Core의 재진입·스레드 종료·ABI·확장 계약 |
| Product | BLOCKED | NOT TESTED — 세 화면·테마·고정 Editor·격리 IME/UIA는 통과 | BLOCKED — 실제 한국어 IME·스크린 리더, 다중 창·docking·외부 GPU Viewport |
| Performance | BLOCKED | NOT TESTED — 독립 CPU 증분·D3D12 화면 밖·WARP 복구는 통과 | BLOCKED — 제품 경로의 대형 부하, 실제 입력→표시·유휴·통합 메모리 |
| Developer Experience | BLOCKED | NOT TESTED — 공통 API·진단·고정 Designer/Preview는 통과 | BLOCKED — 독립 작성자·IDE·제품 Hot Reload·범용 Designer |

P3-04의 23개 기준 심사를 완료했다. 수명 롤백 결함을 수정한 뒤 Release CTest 15개를 포함한 최종 검사 25개가 통과했다. 네 제품 게이트의 판정은 **BLOCKED**다. [품질 게이트 보고서와 최초 실패·최종 원자료](PHASE3_QUALITY_GATES.md) · [ADR 초안 모음](../adr/README.md) · [설계 기준선 초안](../PHASE3_DESIGN_BASELINE_DRAFT.md)

## 재현

MSVC x64 개발자 셸과 Ninja에서 새 Release 폴더를 준비한다. 선택형 `GUI_BUILD_P3_MARKUP_STUDY`가 새 호스트와 검사를 등록한다. 기존 후보와 소비자 빌드는 이전 타깃과 공개 계약을 사용한다. 새 호스트와 변환기는 실험 규약 `p3-markup-shared-runtime-v1`, 평가기는 `p3-assessment-v1`로 기록했다. 스타일 범위, 공통 편집 모델, 후보 통합 비용은 재검토 조건이다. [CMake 타깃](../../prototypes/phase3-markup/CMakeLists.txt)

```powershell
cmake -S . -B out/phase3-review-new -G "Ninja Multi-Config" -DBUILD_TESTING=ON -DGUI_BUILD_P3_MARKUP_STUDY=ON
cmake --build out/phase3-review-new --config Release --target gui_phase3_markup gui_phase3_designer gui_phase3_nested_editor
ctest --test-dir out/phase3-review-new -C Release -R '^phase3_' --output-on-failure
python tools/run_phase3_markup.py --executable out/phase3-review-new/prototypes/phase3-markup/Release/gui_phase3_markup.exe --output out/phase3-markup-new
python tools/phase3_assessment.py --input benchmarks/results/phase3/2026-11-23/assessment-evidence-01/observations.json --output out/phase3-assessment-new.json
```
