# P2-12 공유 행 모델 구조 변경 규약

등록일: **2026-11-17 · Asia/Seoul**. [기계 규약](../../fixtures/hybrid-row-structure.json).
[값 변경 pilot](HYBRID_ROW_STAGING_PROTOCOL.md)의 whole/shared 모델에 삽입·삭제·재정렬·재삽입·clear를
추가한다. 8/32/128개 목록, 두 정책×counts/control을 같은 Hybrid View/외부 style/preflight 입력으로 대조한다.
SDK·경쟁 framework·전경 창은 사용하지 않는다. 기본 정책/제품 API 승격과 성능 순위는 판정하지 않는다.

## 구조 변경과 강한 오류 복구

whole-model은 기존 vector<Row> staging 사본에서 insert/erase/reverse/clear를 수행한다.
shared-rows는 새 빈 Table에 필요한 기존 shared_ptr<const Row>만 복사하고 삽입 Row만 새로 만든다.
새 Table을 staged Model에 설치한 뒤 전체 validate가 성공해야 View가 Model을 move 게시한다.
기존 Table/Row는 const이고 수정하지 않는다. 삭제·재삽입이나 clear 뒤 같은 ID는 새 Row여야 한다.
값 증가는 기존 Table clone+대상 Row1개 복사를 유지한다.

삽입은 ID·UTF-8·값·위치·중복·2,047개 node 예산을 먼저 검사한다. 실패한 조회/삽입과 부분 구조 변경 뒤
명시적 오류는 active model/prepared frame/current handle을 보존한다. 빈 목록의 reverse/clear도 지원한다.
구조 갱신마다 revision은 기존 View 방식대로 변하고, render 없이 erase→insert해도 과거 handle은 부활하지 않는다.

## 계수 확장

이 실험의 GUI_ROW_STRUCTURE_STUDY에서만 기존6개 계수에 다음3개를 추가한다. 값 변경 v1의 JSON과
계수 단위는 그대로 유지한다. 새 계수도 PRIVATE 연구 target에만 있고 일반 DynamicList는 교체하지 않는다.

| 필드 | 관찰 단위 |
|---|---|
| row_creations | Card를 받는 fresh Row constructor 완료. Row copy/move constructor는 포함하지 않음 |
| structural_table_builds | 등록 구조 연산의 빈 Table/reserve 준비 완료. 초기 root 구성·값 변경 Table clone은 제외 |
| retained_pointer_copies | 구조 Table에 보존하는 기존 행 shared_ptr 복사. 새 행 포인터의 이동·slot 재배치·모든 참조 연산 총량은 아님 |
| 기존 table_copies/pointer_slots_copied | 값 변경에서 수행하는 행 포인터 Table의 vector copy/복사 slot. 구조 build와 분리 |

초기 fresh Row는 N개, 정상/재삽입은1개다. 부분 삽입 후 오류에서 생성됐지만 게시하지 않은 Row도 기록한다.
whole 모델의 staging Row copy는 변경 전 목록 크기만큼이며 shared 구조 연산은 기존 Row를 복사하지 않는다.
수명 종료/할당·문자열/조회/Frame/모든 shared_ptr 이동·참조 연산은 이 계수가 아니다. 실패한 allocation/
copy constructor 주입도 범위 밖이다. timings/allocation_bytes는 null이며 control counter도 null이다.

## 21단계와 불변 history

initial → added 삽입 → reverse → added 증가 → 삭제 → 과거 handle 거부 → 같은 ID 재삽입 → 과거 handle
거부 → 중복/없는 삭제/잘못된 위치/부분 삽입 오류4종 → 새 added 증가 → clear → 과거 handle 거부 →
item-0 재삽입 → 과거 handle 거부 → 새 item-0 증가 → 한 항목 reverse → clear → 빈 idle을 실행한다.

매 단계의 전체 cards·node/paint·값·순서를 oracle과 대조한다. 삭제/재삽입/clear의 과거 handle 거부4회,
실패 rollback4회를 검사한다. shared는 단계마다 root 게시/rollback과 유지 행 identity를 검사하고
21개 과거 root의 내용/순서를 owner 종료 뒤 다시 확인한다. unsupported whole identity/history는 null이다.
별도 현재 handle을 가진 owner의 종료도1 frame probe로 확인하며21단계 trace에 합산하지 않는다.

**새 process12개·trace252 frame·별도 teardown probe12 frame·rollback48회·stale 거부48회**다.
counts3개 process 합계의 기대값은 다음과 같다.

| 계수 | whole-model | shared-rows |
|---|---:|---:|
| Model copy | 45 | 45 |
| root 참조 복사 | 0 | 45 |
| Row copy / 논리 fields | 1,884 / 5,652 | 9 / 27 |
| fresh Row 생성 | 180 | 180 |
| 값 변경 Table clone / pointer slot | 0 / 0 | 9 / 345 |
| 구조 Table build / 보존 pointer 복사 | 0 / 0 | 27 / 849 |

포인터 복사와 행 생성은 전체 memory/allocator 총계가 아니다. history 유지와 teardown owner는
정확성용 probe이며 성능 반복군이 아니다. 초기 생성·과거 root 유지와 실제 비용은 별도 비교한다.

별도 두 native unit에서 renderless 재삽입·삽입/삭제/reverse/clear 후 실패·UTF-8/위치/중복/한계 거부,
유지/신규 행 identity·과거 root/Frame 보존, 게시하지 않은 삽입 행의 해제, 마지막 retained root를
놓으면 삭제 행이 해제되는 것, 현재 이벤트 보존·move/expired 수명을 검증한다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_HYBRID=ON -DGUI_BUILD_DYNAMIC_LIST=ON -DGUI_BUILD_ROW_STAGING_STUDY=ON -DGUI_BUILD_ROW_STRUCTURE_STUDY=ON
cmake --build out/authoring-contract --config Release --parallel 2
python tools/hybrid_row_structure.py --build out/authoring-contract --output out/row-structure-run
```

source commit/manifest·실제 명령/size·exe/process/recording/validation SHA-256·원시 입력·Release 정의를
보존한다. 값 변경 v1/입력 사전 검사·전체 회귀도 확인한다. 다음은 counter 없는 비용 pilot이며
통제 비용·heap/peak memory·일반 수명·State/Layout/Rendering 대안과 G2/제품 Core는 후속이다.
