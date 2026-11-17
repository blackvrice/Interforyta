# P2-12 과거 모델 보존 비용 규약

등록일: **2026-11-17 · Asia/Seoul**. [기계 규약](../../fixtures/hybrid-row-history.json).
기존 whole/shared 모델을 같은 FIFO 보존 정책으로 비교한다. 제품 Core/기본 정책을 바꾸지 않는다.
SDK·경쟁 framework·전경 창은 사용하지 않는다. 실제 메모리 크기/peak는 이번 계측 범위 밖이다.

## 고정 과제와 보존 의미

8/32/128개 row, 기존 외부 style·1440×900 dark theme·모든 화면 밖 row를 사용한다.
value는 initial→마지막 ID의 실제 callback→updated→idle, structure는 initial→삽입→reverse→삭제→
clear→같은 ID의 새 값 재삽입→idle이다. 현재 Frame은 이전 [비보존 비용 규약](HYBRID_ROW_COST_PROTOCOL.md)과 같다.

보존 한도는 **0/1/4개 Model**이다. initial과 성공한 각 mutation 직후, prepare 전에 캡처한다.
idle은 새 버전이 아니다. 한도에는 현재 버전 복사본도 포함한다. value는 총2개 버전이므로 한도4에서도
최대2개이며, structure는 clear의 빈 버전을 포함해 총6개 버전이어서 한도1/4의 FIFO 제거를 모두 실행한다.
한도0은 보존/캡처/제거가 없다. 빈 History 객체 생성/종료는 있어 이전 host와 같은 반복군으로 합치지 않는다.

두 정책 모두 같은 `vector<Entry{step, Model}>`에 const 조회만 허용한다. whole의 Model 복사본은
row payload를 복사하고 shared의 복사본은 불변 Table root를 참조한다. 한도1은 undo 1단계라는 뜻이 아니다.
사전 reserve(limit+1)는 model_ms에 포함한다. 캡처 직후 한도+1개가 잠깐 존재하며 별도 FIFO 제거에서
앞 Entry의 해제·뒤 Entry move·마지막 moved-from Entry 소멸을 처리한다. 한도 외 무제한 root를 보존하지 않는다.

## 정확성과 시간 실행 분리

전용 비용 target은 row/model/scope counter flag가 있으면 컴파일을 거부한다. pilot에는 row/root identity·
weak row observer·history의 별도 렌더링이 없다. 매 단계 실제 보존 개수/step ID를 읽되 모델 조회 사본은 만들지 않는다.
현재 모든 cycle의 전체 Frame JSON을 serialize하고 bytes/FNV-1a64·row/native frame/style 실행을 검사한다.
process 첫 cycle의 모든 현재 Frame을 전체 witness로 남기고 독립 Python oracle과 대조한다.

`--check`는 정확성 전용이다. 각 phase 뒤와 원래 owner 종료 뒤에 **그때 남아 있는 모든 Model**을 새 View/
같은 style로 재생해 저장 당시 step/event의 전체 화면을 만든다. 모든 cycle의 replay hash와 첫 cycle의
전체 replay witness를 oracle과 대조한다. 이 재생은 모델 복사/렌더링·style 재읽기를 포함하므로 pilot에
넣지 않으며 check의 시간도 성능 통계에 합치지 않는다. owner 종료 뒤 handle은 거부되어야 한다.
native unit은 FIFO/불법 호출·실패 캡처의 기존 버전 보존, 과거 Frame·owner 종료 뒤 화면 불변, 제거와
최종 해제 뒤 shared Row/Table의 실제 weak expiration을 검사한다. 이 observer도 pilot에는 없다.

## 포함 구간

모든 구간은 steady_clock wall ms이며 순차적이다.

| 구간 | 포함 범위 |
|---|---|
| style_ms | 새 style 파일 read/parse/preflight. OS cold cache를 강제하지 않음 |
| model_ms | 입력·Model/View 구성·검증, 준비 style 이동, History 객체와 FIFO 슬롯 reserve |
| phase_mutate_ms | 실제 callback/구조 event·staging·검증·게시·기존 모델 해제 |
| phase_capture_ms | Entry 생성·version ID·Model 복사. 한도0/idle에는 필드가 없음 |
| phase_evict_ms | 한도를 초과한 단계만 FIFO 제거·Entry 이동/해제. 실행하지 않으면 필드가 없음 |
| prepare/record/serialize/release | 전체 화면 구성/이전 snapshot 교체, caller Frame 복사, JSON 직렬화, caller Frame/wire 해제 |
| teardown_ms | 먼저 원래 owner/model/style/frame/handler 해제. 보존 history와 weak handle은 아직 있음 |
| history_release_ms | 남은 버전·FIFO capacity·History 객체 최종 해제. 원래 owner는 이미 없음 |
| handle_release_ms | 종료 확인용 weak handle/ID와 마지막 owner control block 해제 |

history_work_ms는 sample별 capture+evict+history_release 합이며 모델 reserve는 model_ms에 있다.
construct_ms와 prepare_record_ms·recorded_work_ms도 sample에서 합한 뒤 중앙값을 구한다.
recorded_work는 기록 구간 합이며 전체 cycle wall time이 아니다. check replay·hash/witness·profile I/O와
clock/map/보존 ID 배열 구성은 시간 밖이다. 검사 자체의 cache 영향은 완전히 제거하지 못한다.

현재 모델과 같은 root를 보존하면 owner 종료 비용의 일부가 history 최종 해제로 이동할 수 있다.
structure의 clear는 이전 모델을 지워도 history가 과거 row를 보유할 수 있다. 최종 구조 모델은1개 row,
value는 N개여서 서로 다른 시나리오의 teardown을 같은 크기라고 비교하지 않는다.
allocation_bytes/memory_bytes/independent_layout_ms는 모두 null이며 포인터 수를 바이트 절감으로 변환하지 않는다.

## 반복·재현·판정 한계

3 sizes×2 scenarios×3 limits×2 policies를3회차 순차 실행하고 짝수 회차에 전체 쌍 순서를 뒤집는다.
pilot은 **108 process·1,404 cycle·7,020 current Frame**, warmup3 제외 sample10 기준
**1,080 cycle·5,400 current Frame**이다. current 전체 witness는540개다. process sample10의 중앙값을
구한 뒤 process 중앙값3개의 min/median/max를 표시한다. frame/cycle을 독립 process 표본으로 세지 않는다.

check는1회차 **36 process·72 cycle·360 current Frame**이다. 추가 replay는 따로 집계한다.
고정 source/명령/exe·receipt/profile SHA-256, 실제 컴파일 정의, 누락/중복/재정렬/타입/비유한 시간/
잘못된 history·현재/과거 화면을 거부한다. 별도 `verify_results`로 모든 통계와 두 CSV를 원시 자료에서 재계산한다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_HYBRID=ON -DGUI_BUILD_DYNAMIC_LIST=ON -DGUI_BUILD_ROW_STAGING_STUDY=ON -DGUI_BUILD_ROW_STRUCTURE_STUDY=ON -DGUI_BUILD_ROW_HISTORY_STUDY=ON
cmake --build out/authoring-contract --config Release --parallel 2
python tools/hybrid_row_history.py --build out/authoring-contract --check --output out/row-history-check
python tools/hybrid_row_history.py --build out/authoring-contract --output out/row-history-pilot
```

로컬 순차 예비 측정이며 다른 PC 작업/CPU affinity/cache/scheduler를 통제하지 않는다. 한도 증가에 따라
비용이 단조 증가한다고 가정하거나 단일 구간으로 일반 우열을 판정하지 않는다. 긴 문자열·다른 변경 빈도·
일반 history/undo API·heap/peak memory·순수 layout·일반 중첩 수명·작성성/진단 통제·G2는 후속이다.
