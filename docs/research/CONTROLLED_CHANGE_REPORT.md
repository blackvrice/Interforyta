# P2-12 C2 같은 변경·진단 통제 trial 결과

실행일: **2026-11-18 · Asia/Seoul**. 소스: `f8471ab`.
사전 등록한 **새 snapshot12개×5stage=60build**, configure12회와 **성공 native recording48개/864Frame**을
모두 검증했다. 알려진 compile 거부9회·AST startup 거부3회는 예상대로 관찰됐으며 성공 Frame 수에 넣지
않았다. 모든 snapshot이 원본 source bytes로 돌아왔고 원래 GraphicsUI/SDK 소스는 trial에서 수정하지 않았다.
전체 **CTest124개·Python430개**가 통과했다.
[사전 규약](CONTROLLED_CHANGE_PROTOCOL.md) · [기계 입력](../../fixtures/controlled-change.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-18/controlled-c2-audit-01.json) ·
[독립 재검증](../../benchmarks/results/authoring-prototypes/2026-11-18/controlled-c2-validation-01.json)

## 같은 요구와 실제 실행

C1의 ready metric label 앞에 `Metric • `를 붙이고 Latency button을 `Apply change`·192×36으로 바꿨다.
실제 callback24→42와 reverse/resize/theme/error/retry 후 값 보존, Settings9Frame 불변을 유지했다.
기대 결과는 원래 C1 oracle에 이 요구만 적용한 별도 C2 oracle이다. frame/node/paint 전체·타입·순서·좌표가
실제 실행과 일치해야 통과한다. C++ host의 원본 model 관찰·실제 callback 검사는 유지했다.

원본 snapshot→변경→known fault→C2 복구→원본 복귀를 Builder/AST/AOT/Hybrid 각각3회 실행했다.
첫/셋째 회차는 위 순서, 둘째는 역순이었다. case마다 새 source/build를 썼고 baseline bootstrap 뒤
동일 target의 warm rebuild를 관찰했다. source/domain/validator/engine은 원본에서 변경하지 않았다.
수정은 snapshot의 각 후보 수동 view/component/style에만 적용했다. 세 후보의 dependency/표시 방식이
같다는 가정은 하지 않았으며 AST/AOT는 같은 DSL 작성의 실행 대안이다.

## 수동 작성 변경 표면

| 실행 경로 | 수정 파일 | 추가 / 삭제 행 | 실제 수정 경계 |
|---|---:|---:|---|
| Builder | 1 | 3 / 3 | C++ component/view |
| DSL AST(shared) | 1 | 2 / 2 | .gui component/view(두 실행 경로 공통) |
| DSL AOT(shared) | 1 | 2 / 2 | .gui component/view(두 실행 경로 공통) |
| Hybrid | 2 | 4 / 4 | C++ view + 외부 style |

행 수는 이 C2 diff의 물리 행이다. DSL button의 layout/text가 한 행에 있어 두 요구의 변경이 한 행으로
계산됐다. 이를 개념 수나 전체 코드 품질·일반 생산성 점수로 바꾸지 않는다. AST/AOT의 동일 `.gui` diff를
두 독립 작성량 표본으로 세지 않는다. Hybrid는 문구의 C++ view와 크기의 외부 style 두 표면을 수정했다.
생성 renderer/map은 build 산출물로 별도 보관했으며 수동 수정량에 넣지 않았다.

## 관찰한 build 경과

단위는 **초**, 독립 source/build3개의 process wall 중앙값이다. configure와 baseline bootstrap을 따로
남겼다. 실제 개별 값·min/max와 자동 stage 경과는 CSV/summary에 있다.

| 경로 | baseline bootstrap | C2 변경 | known fault build | C2 복구 | 원본 복귀 |
|---|---:|---:|---:|---:|---:|
| Builder | 4.686 | 4.726 | 1.354 | 4.701 | 4.570 |
| DSL AST(shared) | 3.752 | 3.533 | 3.628 | 3.596 | 3.569 |
| DSL AOT(shared) | 6.863 | 3.529 | 0.784 | 1.100 | 3.508 |
| Hybrid | 3.787 | 3.645 | 1.625 | 3.596 | 3.587 |

AOT의 known fault는 생성 checker가 C++ header를 쓰기 전에 거부했다. 마지막 유효 header/exe를 보존했고
복구 때 **3/3case에서 header/object/exe의 hash·mtime이 유지**됐다. 같은 C2 생성 bytes로 돌아와
기존 native 산출물을 사용할 수 있었다. native C++ 오류와 AST runtime 오류는 거부 시점/후속 의존성이
다르므로 단순한 공통 진단 시간 순위로 비교하지 않는다.

## 실제 진단과 실패 보존

| 경로 | 실제 거부 시점 | 첫 case의 source 위치 | 분류 |
|---|---|---|---|
| Builder | native-build | app.hpp:93:139 | C2039 |
| DSL AST(shared) | startup-checker | dashboard_change.gui:13:63 | E_NAME |
| DSL AOT(shared) | aot-checker-build | dashboard_change.gui:13:63 | E_NAME |
| Hybrid | native-build | app.hpp:75:151 | C2039 |

fault는 실제 model field를 `missing_metric`으로 바꾼 것이다. Builder/Hybrid의 C++ compiler, AOT의 DSL
생성 checker, AST의 실제 startup checker가 이를 검출했다. 예상 거부 뒤에는 해당 raw 실패 receipt와
수정 source·diff·진단 file/line/category를 보관했다. build가 실패한 exe는 실행하지 않았다.
AST에서는 build 성공과 native startup 실패를 각각 보존했다. 실패/복구를 숨기거나 성공 sample에 섞지 않았다.
compiler 출력은 실행기의 stdout/stderr 문자열 수집 방식으로 보관되며 source 파일은 원본 bytes다.

## 시간과 생산성의 한계

corpus는 한 AI가 요구·원인·복구를 알고 작성했다. 세 회차는 그 source 변경 corpus의 **scripted replay**다.
`patch_apply_ms`는 snapshot/보관 파일 쓰기를 포함하고, `apply_build_validate_ms`는 source diff/manifest·
build·실행·기록 검증/보관을 포함하는 자동 stage 경과다. 이것을 새 코드를 생각하고 작성한 TTM이나
blind 원인 탐색 TTD로 바꾸지 않았다. **TTFA/TTFI/TFC/TTM/blind TTD는 null**이다.

세 후보의 수정 표면·정확성·빌드 의존성·오류 보고 위치/거부 stage를 제한 범위에서 비교할 근거는 있다.
사람군/독립 작성자의 일반 생산성이나 자연 발생 bug의 진단 능력까지 비교한 결과는 없다. 다른 PC 작업·
OS cache·scheduler·전력/온도도 완전히 통제하지 않았다. 작은 native process wall은 생성/전체 trace/JSON/
startup/exit가 섞인 값이며 UI frame 시간/입력 표시 지연으로 사용하지 않는다.

## 원시 증거와 재계산

[전체12case/모든 stage/통계](../../benchmarks/results/authoring-prototypes/2026-11-18/controlled-c2-trial-01/summary.json) ·
[60stage CSV](../../benchmarks/results/authoring-prototypes/2026-11-18/controlled-c2-trial-01/stages.csv) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-18/controlled-c2-contracts-01.json) ·
[trial controller](../../benchmarks/results/authoring-prototypes/2026-11-18/controlled-c2-trial-controller-01.json) ·
[source 경계 검토](../../benchmarks/results/authoring-prototypes/2026-11-18/controlled-c2-source-review-01.json)

각 stage에 실제 source/patch·원본 manifest·before/after exe/object/header/map hash·명령·exit code·
stdout/stderr·recording/검증·진단을 연결했다. 실제 Release 정의에서 C1/AST/AOT/shared와 SDK/경쟁
framework/BUILD_TESTING OFF를 확인했다. snapshot commit은 부모 anchor이고 변이 source는 별도 SHA다.
과거 exe는 stage마다 재빌드했으며 배포하지 않는다. 그 SHA는 실제 process와 before/after 상태에서
캡처했고, 마지막 복귀 exe는 남은 local workspace와 다시 대조했다.

독립 verifier가 source patch를 재구성해48개 전체 recording·9+3거부·원본 복구·20개 통계 group과 CSV를
재계산했다. 등록한 C2 trial은 완료했으며 [P2-12 종합 판정](P2_12_COMPARISON_REPORT.md)에서 이전 상태/
layout/비용/메모리 증거와 함께 해석한다. 사람군/blind 생산성은 P1의 별도 잔여 과제다.

같은 source에서 새 경로를 사용해 재현한다. 기존 출력/작업 디렉터리는 재사용하지 않는다.

```powershell
python tools/run_controlled_change.py --output out/my-c2-results --workspace out/my-c2-work
python tools/verify_controlled_change.py out/my-c2-results
```
