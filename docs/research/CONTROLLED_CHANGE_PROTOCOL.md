# P2-12 C2 통제 변경·진단 trial 사전 규약

등록일: **2026-11-18 · Asia/Seoul**. 상태: **등록12case/3회 검증 완료**. [실제 결과](CONTROLLED_CHANGE_REPORT.md).
[기존 C1](AUTHORING_COMPONENT_PROTOCOL.md)의 사전 편집 시간이 없었던 한계를 보완하기 위해,
같은 변경과 알려진 오류의 실행 조건·순서·성공 기준을 편집/보관 실행 전에 고정한다.
독립 사람군·blind 원인 탐색을 만들 수는 없으므로 P1-08~10의 그 조건은 계속 별도 미완료다.

## C2 변경과 고정된 관찰

기준은 세 독립 작성 후보의 C1 Dashboard와 Settings, 기존18Frame이다.

1. ready 화면의 모든 metric label 앞에 `Metric • `를 붙인다. 실제 값/순서/width/theme별 위치는 유지한다.
2. ready 화면의 Update latency button 문구를 `Apply change`로 바꾸고 크기를192×36으로 바꾼다.
3. 실제 callback의 Latency24→42·reverse/resize/theme/error/retry 후 보존을 유지한다.

Settings9Frame은 원본과 같아야 한다. C1 oracle에 위 세 요구만 별도의 C2 기대 결과로 적용하고,
node/paint 전체·타입·순서·실제 model/실행 경로를 대조한다. 원본 source/기대 JSON을 직접 고쳐
성공 처리하지 않는다. domain fixture·검증기·engine 대신 각 후보의 수동 작성 component/view/style을
고친다. Builder는 C++ view, DSL은 `.gui`, Hybrid는 C++ view와 외부 `.gstyle`이 변경 표면이다.
AST/AOT는 같은 DSL 작성 후보의 두 실행 대안이며 후보 네 개로 세지 않는다.

## 진단 과제와 실행 단계

C2가 통과한 뒤 metric 표시의 실제 model field 하나를 `missing_metric`으로 바꾼다.
Builder/Hybrid는 native C++의 `card.value`, DSL은 실제 component 호출의 `card.value`를 대상으로 한다.
같은 missing field 의미를 검사하지만 서로 다른 compiler/runtime가 같다는 가정은 하지 않는다.

| 단계 | 완료/기대 결과 |
|---|---|
| baseline | 새 snapshot configure/bootstrap build·원본 C1 18Frame 통과 |
| change | C2 수동 source diff 적용·build·C2 18Frame 통과 |
| known-fault | 위 missing field 주입. Builder/Hybrid/AOT는 build에서 거부, AST는 build 후 실제 startup checker가 거부 |
| recovery | fault만 복구해 C2 source/18Frame과 동일 |
| restore | 원본 source bytes 전부 복구·C1 18Frame과 동일 |

실패한 build 뒤 stale exe를 실행하지 않는다. AOT 실패 시 마지막 유효 generated header/exe의 보존을
확인한다. AST의 runtime 실패와 성공한 build를 분리한다. raw stdout/stderr·진단 file/line/category와
발견 stage를 기록한다. fault 원인과 복구를 이미 알고 있으므로 이 시간은 **blind TTD가 아니다**.

## 순서·반복·비용 정의

실행 경로는 Builder·AST(shared)·AOT(shared)·Hybrid, 각3회이며 각 case에 독립 source/build snapshot을
사용한다. 첫/셋째 회차는 위 순서, 둘째는 역순이다. 순차 실행·Release·parallel2·SDK/경쟁 framework/
BUILD_TESTING OFF의 최소 target을 사용한다. 다른 assistant benchmark/build를 동시에 실행하지 않는다.
bootstrap 뒤 같은 source 변경을 관찰해 warm build 경계를 맞춘다. OS cold cache·다른 PC 작업·전력/온도는
통제하지 못하므로 이를 일반 순위/통계적 우열로 해석하지 않는다. configure/bootstrap는 별도로 기록한다.

12case×5stage=60build, configure12회, 성공 native recording48개/864Frame을 계획한다.
알려진 compile 거부9회·AST startup 거부3회는 예상 부정 검사이며 성공 Frame 수에 넣지 않는다.
실패를 삭제하거나 숨기지 않는다. stage마다 source manifest·실제 command/exe SHA·output hash와
snapshot source diff를 연결한다. 원본 저장소/SDK는 바꾸지 않는다.

변경 corpus는 한 AI가 작성하며 요구·오류를 안다. source diff의 수정 파일/행/byte·수동/생성 코드 경계와
필요한 작성 개념을 비교한다. 자동 patch 적용·build·검증의 실제 wall 경과를 원시 구간으로 기록하되,
사전에 작성한 patch를 반복 적용한 시간을 인간/AI의 원인 탐색이나 새 코드를 생각한 시간으로 바꾸지 않는다.
`ttfa/ttfi/tfc/ttm/blind_ttd`는 null을 유지한다. build process 경과·자동 cycle 경과·진단 stage와 수정량은
서로 다른 관찰값이다. AST/AOT의 code diff는 같은 DSL 변경이며 둘을 독립 작성량 표본으로 합치지 않는다.

## 완료 판정과 남는 한계

모든12case의 기준/C2/복구/원본 복귀, 알려진 거부 stage, source 원본 복구·raw diff/진단/build/실행/통계를
검증하고 후보별 변경 표면·compile/runtime 경계·자동 비용의 제한된 비교표를 만들면 이 등록 trial을 완료한다.
P2-12 종합 비교는 이 제한을 명시하고 앞선 정확성·state/layout/비용/메모리 증거와 함께 감사한다.
실제 개발자 생산성의 일반 순위나 blind TTD·사람군 결과를 확보했다고 쓰지 않는다. 제품 아키텍처/문법 채택과
G2 최종 판단은 남는 요구와 한계를 포함해 별도 단계에서 검토한다.
