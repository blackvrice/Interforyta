# P2-12 정상 변경의 행 staging 복사 축소 규약

등록일: **2026-11-17 · Asia/Seoul**. [기계 규약](../../fixtures/hybrid-row-staging.json).
Hybrid의 같은 View/Frame/외부 style와 입력 사전 검사 정책에서 전체 모델 복사와 불변 행 공유를 비교한다.
일반 target이나 최종 아키텍처를 승격하지 않는다. SDK·전경 창·경쟁 framework는 사용하지 않는다.

## 두 모델의 소유권과 갱신

| 정책 | staging과 정상 단일 항목 변경 |
|---|---|
| whole-model | Model의 vector<Row>를 복사하며 N개 Row copy constructor 실행. 사본의 대상 값을 변경한 뒤 전체 검증·게시 |
| shared-rows | Model은 shared_ptr<const Table>을 복사. 대상 ID를 찾은 후 N개 shared_ptr<const Row> 포인터 목록과 대상 Row1개를 복사. 새 불변 root를 사본에 설치하고 전체 검증·게시 |

View는 기존처럼 Model next를 만들고 edit·validate가 성공한 뒤 move로 게시한다. 두 모델의 move assignment는
nothrow임을 확인한다. Shared의 공개 snapshot은 const Table/const Row만 제공하며 mutable alias를 내보내지 않는다.
실패한 stage는 active root를 바꾸지 않는다. 이전 root/Frame은 성공 갱신 뒤에도 이전 값을 소유한다.
변경하지 않은 Row는 같은 객체를 공유하고, 바꾼 Row만 새 객체여야 한다.

이 pilot은 **값 변경 전용**이다. 삽입/삭제/재정렬·목록 크기 변경·일반 callback에 mutable vector 제공은
후속이다. 현재 shared 방식도 포인터 목록 N개 복사와 전체 검증/렌더를 수행한다. 상수 시간 갱신이 아니다.
초기 shared 모델은 행별 객체/참조 카운트를 구성하므로 그 비용도 최종 선택 전에 따로 비교해야 한다.

## 실제 계수와 제외 범위

공통 Row wrapper의 copy constructor와 두 Model copy constructor의 **완료**를 관찰한다.
포인터 목록 복사는 실제 Table clone 직후 별도 기록한다. counts/control은 같은 소스이며
GUI_ROW_STAGING_COUNTS만 다르다. 일반 target은 새 모델·관찰자를 포함하지 않는다.

| 필드 | 의미 |
|---|---|
| model_copies | 완료한 연구용 Model copy constructor 수. 두 정책 모두 정상 stage당1 |
| root_refs_copied | shared Model copy constructor가 복사한 root 참조 수. 모든 shared_ptr 복사 총계가 아님 |
| table_copies / pointer_slots_copied | 명시 Table clone 수와 복사된 행 포인터 slot 수 |
| row_copies / row_fields_copied | 완료 Row copy constructor와 논리 Card field3개(id/title/value) 수 |

입력 생성의 이동, cards 조회 사본·snapshot getter의 root 참조, callback/string/Frame 복사,
검증용 set/문자열, allocator/참조 카운트 총량은 계수하지 않는다. 실패한 allocation/copy constructor의
강제 주입도 범위 밖이다. 이 계수는 이전 generic staging payload 계수와 다른 관찰 단위이며
합치지 않는다. timings/allocation_bytes는 null이다. control의 counter도 null이며0으로 대체하지 않는다.

## 등록 입력과 검증

8/32/128개의 기존 item-i metric/button row, root/title·1440×900·외부 dynamic style를 사용한다.
화면 밖의 row도 모두 생성한다. 두 정책 모두 명시 monostate metadata와 preflight-type을 사용한다.
8단계 전체 node/paint·값·순서를 oracle과 대조한다.

| phase | whole Model / Row copy | shared Model / Table / Row copy |
|---|---:|---:|
| initial / missing_handle / typed_rejected / idle / teardown | 0 / 0 | 0 / 0 / 0 |
| missing_id_rejected | 1 / N | 1 / 0 / 0 |
| partial_write_rejected | 1 / N | 1 / 1 / 1 |
| incremented_last | 1 / N | 1 / 1 / 1 |
| incremented_first | 1 / N | 1 / 1 / 1 |

Table1회는 N개 pointer slot 복사를 포함한다. partial-write는 사본의 마지막 값을 바꾼 뒤 명시적으로
실패하며 active model/prepared frame이 보존돼야 한다. 이후 마지막/첫 ID의 정상 callback이 성공한다.
마지막 값은 N, 첫 값은1, 다른 값은 원래 i여야 한다. node2N+2/paint4N+3·typed input N·native frame8·
style revision/읽기 시도/성공1을 확인한다. teardown event 거부와 초기 Frame 보존도 검사한다.

두 정책×counts/control×3 sizes를 순차 실행해 **새 process12개·96 frame·rollback36회**를 수집한다.
counts 합계 whole은 Model12/Row672/field2,016, shared는 Model12/root12/Table9/pointer slot504/Row9/field27이다.
시간·메모리 절감률이나 전체 architecture 순위를 이 결과로 계산하지 않는다.

별도 두 native unit에서 실제 ctor/Table 계수·부분 변경/UTF-8 검사 실패·overflow·빈 모델/최대 한계,
공유 root의 불변성·연속 갱신·변경하지 않은 행 identity·과거 Frame·style 복구·move/stale/expired 수명을 검증한다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_HYBRID=ON -DGUI_BUILD_DYNAMIC_LIST=ON -DGUI_BUILD_ROW_STAGING_STUDY=ON
cmake --build out/authoring-contract --config Release --parallel 2
python tools/hybrid_row_staging.py --build out/authoring-contract --output out/row-staging-run
```

source commit/manifest·실제 size 명령·exe/process/recording/validation SHA-256·입력·generated Release 정의를
보존한다. 기존 입력 사전 검사·네 경로 staging copy·전체 회귀도 확인한다. 정상 값 갱신 pilot 이후
구조 변경·할당/메모리·통제 비용·일반 수명·G2/제품 Core는 별도로 판정한다.
