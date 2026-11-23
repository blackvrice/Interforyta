# P3-02 정량·정성 평가 완료

A~G의 여섯 평가 축 42개에 원시값, 지원 범위, 비교 조건, 신뢰도와 미측정 사유를 기록했다. 공통 API 검사와 화면 밖 CPU 갱신 시간이 정규화 조건을 충족했다. 나머지 네 축은 보조 증거와 함께 주 지표를 `null`로 기록했다. [사전 등록](../../fixtures/phase3-assessment-protocol.json) · [후보별 근거 및 원자료 해시](../../benchmarks/results/phase3/2026-11-23/assessment-evidence-01/evidence.json)

| 평가 축 | 비중 | 평가와 신뢰 범위 |
|---|---:|---|
| 개발 생산성 | 25% | 독립 참가자의 같은 편집·복구 시간은 결측이다. 자동 편집 적용·오류 거부 시간은 P3-01 보조 원자료로 유지했다. |
| API 사용성 | 20% | A~G가 Settings 입력·Save, 중첩 선택 명령, 두 행의 문자열 바인딩, 거부 후 기존 입력, Dashboard Retry 다섯 검사를 모두 통과했다. 등록한 동작 검사의 신뢰도이며 독립 작성 난이도는 후속 근거다. |
| 런타임 성능 | 20% | 같은 8노드 Editor 화면의 입력 처리와 CPU 프레임 준비 P95를 측정했다. 한 Windows x64 호스트와 MSVC 19.44 Release 구성, 화면 밖 기록 조건에 한정한다. GPU·표시·제품 규모에서는 별도 측정이 필요하다. |
| 디자인 표현력 | 15% | 두 Inspector 행의 공유 스타일, Dashboard 반응형 크기, 테마 전환을 근거로 남겼다. 전체 후보의 Designer 소스 왕복과 폭넓은 반응형 공통 검증이 없어 주 지표는 결측이다. |
| 유지보수성 | 10% | Stable ID, 목록 복구, 마지막 유효 스냅샷과 이전 핸들 거부를 재검증했다. 후보 전체에 공통으로 적용한 증분 의존성·호환성 관찰이 없어 주 지표는 결측이다. |
| 개발 도구 및 진단 | 10% | A의 bounds 메시지와 B~G의 소스 위치, 오류 이후 Preview 보존을 기록했다. 동일 IDE·자동완성·작성 흐름에 대한 후보 전체 기록이 없어 주 지표는 결측이다. |

CPU 시계는 라이브 버튼 핸들 조회 전에 시작하고 입력 처리와 새 프레임 준비 직후 끝난다. 후보 로드·파싱과 프레임 복사·직렬화는 시계 밖에 있다. 후보별 프로세스 5개에서 각각 워밍업 64회와 측정 256회를 같은 순서로 수행했다. 라운드마다 후보 실행 순서를 돌렸으며 모든 갱신의 두 바인딩을 검사했다. 측정 8,960개와 독립 기대값에 맞는 전체 프레임 체크포인트 70개를 보관했다. G의 측정 경로는 P3-01의 결합 편집과 같은 typed C++ Editor다. [측정 규약과 프로세스별 원자료](../../benchmarks/results/phase3/2026-11-23/assessment-evidence-01/evidence.json)

| 후보 | API 통과 수 | CPU 갱신 P95 | 평가에서 유지하는 근거와 채택 전 확인할 조건 |
|---|---:|---:|---|
| A C++ Builder | 5/5 | 5.20 µs | typed API와 독립 엔진의 대조군. 등록 오류는 bounds 메시지를 냈고, Designer 속성 노출과 소스 위치 연결이 필요하다. |
| B 독립 DSL | 5/5 | 10.40 µs | 선언과 중첩 호출 위치를 연결하는 진단 비교군. 배포 및 생성기 유지 비용을 종합 검토해야 한다. |
| C C++ + 외부 Style | 5/5 | 6.50 µs | 외부 스타일의 검증·복구가 있는 혼합 비교군. 일반 선택자와 Designer에서의 스타일 편집 범위를 확인해야 한다. |
| D XML + C++ | 5/5 | 9.90 µs | 선언적 구조와 인라인 레이아웃의 기준 경로. 외부 스타일 의존성을 포함한 제품 편집 흐름은 후속이다. |
| E XML + CSS + C++ | 5/5 | 10.60 µs | 공유 레이아웃과 소스 진단을 검증한 설계 후보. CSS 부분집합, 문서 변환과 IDE 유지 비용을 검토해야 한다. |
| F HTML-like + CSS | 5/5 | 10.90 µs | 익숙한 태그 작성 방식의 비교군으로 유지한다. 제품 문법 채택은 호환 범위와 사용자 기대를 검증할 때까지 보류한다. |
| G typed C++ + 선언형 | 5/5 | 7.80 µs | 작성 방식을 바꿔도 상태와 오류 복구가 유지된 설계 후보. 소스 소유권, 두 경로의 증분 변경과 IDE 통합 근거가 필요하다. |

API는 높을수록, CPU P95는 낮을수록 유리한 min-max 정규화를 사용했다. API는 전 후보가 동률이라 같은 점수로 처리했다. CPU P95는 프로세스별 전체 원시 표본을 합쳐 nearest-rank로 산출했으며 B·D·E·F의 프로세스별 결과 범위는 일부 겹친다. 이 수치는 해당 CPU 과제의 증거로 유지한다. 결측 축의 가중치 60%는 재배분하지 않았다. 기본 및 ±5%p 변형 31가지 모두 종합 점수와 순위가 `null`이다. 제품 아키텍처 선택은 P3-05에서 수행하며 G2는 **CONDITIONAL**, G3는 **BLOCKED**다. [정규화 입력](../../benchmarks/results/phase3/2026-11-23/assessment-evidence-01/observations.json) · [평가 출력](../../benchmarks/results/phase3/2026-11-23/assessment-evidence-01/assessment.json)

후속 P3-03에서는 가중치 변화에 따른 관측 기여분, 결측 경계와 프로세스 편차를 별도로 분석했다. [가중치 민감도 분석](PHASE3_WEIGHT_SENSITIVITY.md)

## 재현

[P3-01 빌드 절차](PHASE3_AUTHORING_MATRIX.md#재현)로 MSVC Release 실행 파일을 준비한다. 이번 실행은 기존 작성 후보 매트릭스를 포함한 Release CTest 10개와 P3-01 보관본 154개 파일의 해시 검증을 통과했다.

```powershell
$build = "out/p3-authoring-matrix-new"
$exe = "$build/prototypes/phase3-markup/Release"
ctest --test-dir $build -C Release -R '^(phase3_|declarative_dsl_|dsl_named_component_contracts$|controlled_change_tool_contracts$)' --output-on-failure
python tools/run_phase3_assessment_evidence.py --builder "$exe/gui_phase3_nested_builder.exe" --hybrid "$exe/gui_phase3_nested_hybrid.exe" --nested "$exe/gui_phase3_nested_editor.exe" --output out/p3-assessment-evidence-new
python tools/phase3_assessment.py --input out/p3-assessment-evidence-new/observations.json --output out/p3-assessment-replay.json
```
