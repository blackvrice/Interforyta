# P2-12 순수 layout·전체/증분 대안 규약

등록일: **2026-11-18 · Asia/Seoul**. 상태: **규약 설계중·native 미실행**.
중첩 state6경로의 전체 회귀와 증거 보관을 마친 뒤 이 규약을 기계 입력과 실행 코드로 고정한다.
기존 후보의 `prepare`에는 composition/state/schema/paint가 섞여 있다. 이 실험은 그것을
순수 layout 시간으로 바꾸지 않고, 별도 headless layout 연구 대상에서 measure/place를 분리한다.

## 범위와 두 실행 대안

정수 논리 픽셀의 Column/Row/Grid와 leaf의 고정 font-unit intrinsic width·줄바꿈 높이를 사용한다.
padding/gap·균등 slot 분배·남는 픽셀의 앞 순서 배분·min/max를 명시한다. 보이지 않는 branch는
배치에서 제외한다. 실제 글꼴 shaping, CSS/Flex 전체 규격, clipping/scroll/GPU는 포함하지 않는다.
동일 source tree와 event에서 모든 visible box의 stable ID·순서·bounds가 독립 Python reference와
정확히 일치해야 한다. shared recording은 관찰 DTO이며 candidate UI 엔진에 layout을 넣지 않는다.

| 대안 | 구현 | 검증할 비용/위험 |
|---|---|---|
| 전체 재계산 | 매 layout 요청에 모든 참여 subtree를 새로 measure하고 전체 box를 place | 단순성·항상 전체 measure·메모리 보존 없음 |
| immutable subtree cache | 수정 path만 새 node version을 만들고 node version/가용 width/metric 조건으로 measurement를 재사용 | 정확한 resize/내용/style/구조 무효화·cache lookup/prune·retained measurement 비용 |

place는 두 대안 모두 전체 box를 출력한다. cache hit가 있다고 전체 layout/Frame이 O(1)이라고
표시하지 않는다. immutable source staging·cache prune·measure·place의 구간을 나누고 cache가
필요한 추가 자료구조와 실패 rollback/수명을 검사한다. cache의 숫자상 entry 수를 heap bytes로
표시하지 않는다. 관측 계수와 시간 target을 별도 컴파일한다.

## 입력·실행 계획

목록 규모8/32/128, root viewport/반응형 column 수·동일 nested card/leaf 구성을 사용한다.
초기·같은 입력 반복·한 leaf 내용 변경·branch hide/show·순서 변경·narrow resize·narrow 반복·
gap/padding 변경·넓은 폭 복귀·잘못된 수정 거부·owner/cache 종료를 포함하는 유한 event를 고정한다.
구체 좌표/높이·행/열 수와 기대 결과를 기계 입력/독립 oracle에서 재현 가능하게 남긴다.

정확성/계수는 별도 프로세스에서 전체 event의 원본 tree와 전체 box를 기록한다. 시간 실행은
계수 없는 바이너리에서 warmup 후 동일 작업을 반복하며 source staging/measure/place를 나눈다.
전체/증분·규모·회차의 순서를 사전 고정해 교차 실행한다. 반복3회 이상의 새 프로세스와 원시
sample을 남기고 median/IQR·최소/최대·실패를 같은 정의로 집계한다. source/binary/protocol/생성
입력·명령/exit code와 실제 경로를 process receipt로 연결한다. 출력 덮어쓰기를 허용하지 않는다.

사용자가 다른 PC 작업을 할 수 있으므로 scheduler/cache·전력/온도·동시 작업의 완전 통제는
성립하지 않는다. 실행기 자체의 affinity와 순서는 가능한 범위에서 기록하고, 이 조건의 관찰 비용과
회차 간 분산을 보고한다. 통계적 우열·제품 workload의 보편적 성능이나 GPU 결과를 주장하지 않는다.
현 단계 문서는 설계이며 실제 구현/측정 완료로 취급하지 않는다.
