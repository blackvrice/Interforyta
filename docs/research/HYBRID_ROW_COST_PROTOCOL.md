# P2-12 전체/공유 모델 비계측 비용 비교 규약

등록일: **2026-11-17 · Asia/Seoul**. [기계 규약](../../fixtures/hybrid-row-cost.json).
같은 whole/shared 모델과 preflight 입력 정책에서 복사 관찰자를 뺀 별도 비용 실행 파일을 비교한다.
GUI_ROW_STAGING_COUNTS/GUI_MODEL_COPY_COUNTS/GUI_DSL_SCOPE_COUNTS가 정의되면 컴파일을 거부한다.
일반 target/기본 정책은 승격하지 않는다. SDK·경쟁 framework·전경 창은 사용하지 않는다.

## 두 시나리오와 정확성

8/32/128개 item-i row의 기존 geometry·외부 style·1440×900·dark theme를 사용한다.
viewport 밖도 모두 구성하며 가상화·OS 입력·픽셀/GPU 비용은 다루지 않는다.

| 시나리오 | 단계 | 종료 시 row 수 |
|---|---|---:|
| value | initial→마지막 ID 실제 Increment callback→updated→idle | N |
| structure | initial→added 삽입→reverse→added 삭제→clear→item-0 새 값2로 삽입→idle | 1 |

각 cycle은 새 style/model/view로 시작한다. callback/구조 연산은 기존 모델을 그대로 사용하며 모든 phase의
완전한 Frame JSON을 serialize한다. 모든 cycle의 FNV-1a64/UTF-8 bytes·row 수와 native frame/style 실제
실행 통계를 검사하고, process 첫 cycle의 모든 Frame을 oracle과 대조한다. fingerprint는 오류 검사이며
source/exe/원시 receipt SHA-256·전체 witness를 출처 근거로 함께 보존한다.

## 측정 구간

steady_clock wall ms이며 아래 구간은 순차적이고 중첩하지 않는다.

| 구간 | 포함 범위 |
|---|---|
| style_ms | 새 Styles의 파일 읽기·parse·등록 domain의 layout preflight |
| model_ms | N개 입력 생성·Model/View 구성·검증. 준비한 style의 소유권을 List에 이동 |
| phase_mutate_ms | 실제 callback의 handle 조회/입력 생성 또는 구조 event 생성·staging·조회/검증·게시·이전 모델 해제 |
| phase_prepare_ms | composition·전체 검증·node/paint·handler/snapshot 설치와 이전 snapshot 해제 |
| phase_record_ms | caller 소유 Frame 복사 |
| phase_serialize_ms | Frame JSON 문자열 생성·stream 처리. profile/file I/O 제외 |
| phase_release_ms | caller Frame과 JSON wire 해제. owner의 prepared snapshot은 유지 |
| teardown_ms | List/Model/View·prepared frame/handler·style 종료. 아래 weak handle은 아직 보유 |
| handle_release_ms | 종료된 owner의 weak handle/ID와 마지막 owner control block 해제 |

initial/idle의 mutation 시간은 존재하지 않으며0으로 꾸미지 않는다. Frame/JSON 검증·hash·witness 수집,
종료 후 weak handle 거부 확인·metric map/output I/O는 구간 밖이다. 이 검사도 cache/scheduler에 영향을
줄 수 있다. business snapshot 내부 참조 카운트·할당/복사/해제는 해당 구간에 포함한다.
별도 약한 handle은 model/root를 강하게 보유하지 않으며 종료 후 false를 확인한다.

construct_ms는 sample별 style+model 합, phase_prepare_record_ms는 sample별 prepare+record 합이다.
recorded_work_ms는 기록한 모든 구간의 합이며 전체 cycle/process wall time이 아니다.
합계를 sample에서 먼저 구한 뒤 중앙값을 계산한다. pure layout·allocation bytes·retained root 비용은 null이다.
structure의 clear가 N개 모델 해제를 포함하고 최종 teardown은1개 row이므로 value의 N개 종료와 혼동하지 않는다.

이전 correctness host의 root history/행 identity·rollback probe와 모델 조회 사본을 만들지 않는다.
external_history_roots:0은 측정 host의 외부 보존 root가 없다는 뜻이다. 모델 내부 staging/root 공유는 실제 동작이다.
첫 cycle witness는 직렬화된 문자열만 보유한다. 일반 API의 기본 style 경로는 유지하고, 이 실행은 style을
먼저 준비한 뒤 새 List overload로 넘긴다. 이전 default-constructor timing과 같은 반복군으로 합치지 않는다.

## 반복·집계와 한계

3 sizes×2 scenarios×2 policies 쌍을3회차 순차 실행하고 짝수 회차에 전체 쌍의 순서를 뒤집는다.
각 process는 warmup3+sample10이다. **새 process36개·468 cycle·2,340 frame**에서 warmup 제외
**360 cycle·1,800 frame**을 집계하고 process별 전체 witness180개를 보존한다. sample10개의 process
중앙값을 구한 뒤 그 process 중앙값3개의 min/median/max를 집계한다.360개를 독립 process로 취급하지 않는다.

--check는1회차·12 process·warmup1+sample1·24 cycle·120 frame이다. pilot과 섞지 않는다.
실제 native/style 실행, 고정 source/exe/명령·프로필 hash, 누락/중복/재정렬·bool/nonfinite/음수 시간,
counter/history나 메모리0 대체·잘못된 구간/Frame을 거부하고 CSV/통계를 원시 sample에서 재계산한다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_HYBRID=ON -DGUI_BUILD_DYNAMIC_LIST=ON -DGUI_BUILD_ROW_STAGING_STUDY=ON -DGUI_BUILD_ROW_STRUCTURE_STUDY=ON -DGUI_BUILD_ROW_COST_STUDY=ON
cmake --build out/authoring-contract --config Release --parallel 2
python tools/hybrid_row_cost.py --build out/authoring-contract --check --output out/row-cost-check
python tools/hybrid_row_cost.py --build out/authoring-contract --output out/row-cost-pilot
```

로컬 예비 측정이며 다른 PC 작업·CPU affinity/cache·scheduler·OS cold file cache를 통제하지 않는다.
style은 매 cycle 새로 읽지만 cold cache 비용을 뜻하지 않는다. 작은 구간은 clock/scheduling 영향을 받는다.
일반 callback/긴 문자열·대규모/공유 root 보존·memory/allocator·순수 layout·통제 생산성과 최종 구조/G2는 후속이다.
