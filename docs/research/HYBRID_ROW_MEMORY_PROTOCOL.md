# P2-12 초기·보존 모델 메모리 계측 규약

등록일: **2026-11-17 · Asia/Seoul**. [기계 규약](../../fixtures/hybrid-row-memory.json) ·
[규약/수지 검증기](../../tools/hybrid_row_memory.py).
이번 산출물은 **규약과 합성 이벤트 검증**이다. native 할당 관측자와 모델 메모리 probe는 아직 구현하지 않았다.
`measured_memory_bytes`/`process_memory_bytes`/`timing_ms`는 null이며 합성 수치를 실측값으로 취급하지 않는다.

## 측정 질문과 지표의 의미

동일한 데이터·변경 순서에서 whole/shared 모델의 초기 구성·transaction staging·history 보존/제거가
**관측된 C++ 할당 요청량과 살아 있는 요청량**에 어떤 영향을 주는지 확인한다.
주지표는 `intercepted-cpp-requested-bytes`다. 이는 전용 실행 파일의 교체 new/delete 경로에서 실제로 관측한
성공 요청 바이트이며 CRT usable size·heap footprint·private bytes·working set·GPU memory와 다르다.
row/pointer 개수나 vector capacity×sizeof를 실측 메모리로 대체하지 않는다.

| 지표 | 계산과 판정 |
|---|---|
| allocated_bytes | 성공한 관측 allocation 요청 바이트 누계. 재할당은 새 요청으로 누적 |
| freed_bytes | 해제된 allocation ID의 원래 요청 바이트 누계. sized-delete 인자에서 추정하지 않음 |
| live_requested_bytes | allocated_bytes−freed_bytes. 살아 있는 ID별 요청 바이트 합과 일치 |
| live_blocks | 아직 해제되지 않은 관측 allocation ID 개수. 요청0도 성공한 블록이면1개 |
| phase peak | 구간 진입 live를 포함해 각 이벤트 직후 live의 최대. 구간 종료값만 보지 않음 |
| session peak | 전체 이벤트의 live 최대. 구간 peak의 합이 아님 |
| final balance | owner와 history/input을 모두 해제한 뒤 live blocks=0, live bytes=0·할당/해제 누계 일치 |

인라인/stack의 Model·History·optional 저장 공간은 heap 지표에 합산하지 않는다. 향후 sizeof/alignof나
capacity를 보조 metadata로 기록해도 요청 바이트와 더하지 않는다. 성공한 new(0)는 요청0/블록1로
기록하고, backing allocator가 내부적으로 최소 크기를 쓰더라도 그 값을 요청 바이트로 바꾸지 않는다.
실패 요청은 성공 allocated에 포함하지 않으며 본 측정 중 실패가 생기면 그 실행은 무효다.

## 포함·제외 범위와 기존 코드의 연결

host는 **isolated-model-input-validation-history** 범위다. 기존
[WholeModel/SharedModel](../../prototypes/hybrid-cpp-style/row_staging.hpp)과
[History](../../prototypes/hybrid-cpp-style/row_history.hpp)를 그대로 사용하고 allocator/문자열/컨테이너 타입을
pmr 대안으로 바꾸지 않는다. 이 실험의 Model owner는 stack optional이며 기존 View owner 전체 메모리를 재는 실험은 아니다.

| 코드 경로 | 포함되는 성공 요청/해제와 주의점 |
|---|---|
| 입력 | vector<Card>, ID/title의 heap 버퍼. 모델로 이동한 문자열도 원래 allocation ID로 최종 해제까지 추적 |
| WholeModel | vector<Row> 저장소·복사 시 문자열 버퍼·구조 변경 재할당. clear 뒤 남은 capacity도 live에 남음 |
| SharedModel | Table control block/객체·포인터 vector·Row control block/객체·문자열 버퍼·staging clone |
| 검증 | validate_rows의 set 노드·ID 사본과 임시 자료. 모델의 검증 비용에 필요한 transient peak로 포함 |
| transaction | 기존 View::Owner::mutate와 같은 Model copy→edit→validate→nothrow move 게시·stage 소멸. callback/handler 체계는 제외 |
| History | limit+1 Entry vector reserve·Model 사본·eviction/최종 release. root가 같은 경우 중복된 요청으로 세지 않음 |

할당 ID의 **발생 operation**과 해제 operation을 함께 기록한다. 입력에서 발생해 나중 모델/history에서
해제된 블록도 빠뜨리지 않는다. 작업 태그는 타입별 바이트 분해가 아니다. make_shared의 객체와 control block이
같은 요청이면 한 블록만 기록하며 임의 비율로 분리하지 않는다. scalar/array/aligned는 호출 family이며
Row/문자열 같은 의미 타입을 나타내지 않는다.

이번 로컬 MSVC19.44.35228.0의 STL 헤더에서는 allocator의 전역 new 경로, 큰 vector 할당의 추가 정렬
공간, make_shared의 control-block 객체 생성 경로를 확인했다. 따라서 관측된 요청에는 STL이 new 호출
전에 붙인 공간이 포함될 수 있다. CRT가 그 요청 아래에서 더 쓰는 metadata/rounding/fragmentation은 미포함이다.
구현별 상수/SSO 경계를 고정해 바이트를 예측하지 않으며 향후 probe의 실제 overload 도달 검사로 다시 확인한다.
소스 위치/버전/해시는 실행 결과의 local-STL 검토 기록에 남긴다. 다른 STL/Debug/ABI에 그대로 일반화하지 않는다.

Styles/View의 shared Owner·Frame/handler·compose/render/JSON 출력·관측자 저장소·OS/직접 malloc 및
new에서 가로채지 못한 경로는 제외한다. 따라서 결과는 UI 전체 또는 프로세스의 peak memory가 아니다.

## 고정 데이터·작업 순서

3 sizes(8/32/128)×2 scenarios(value/structure)×3 limits(0/1/4)×2 text profiles×2 policies의 **72개 조건**을
등록한다. 후속 native pilot은 조건별 새 process3회·process당1 cycle, 총 **216 process를 계획**한다.
이번 작업에서는 그 process를 실행하지 않았다. 짝수 회차에는 전체 조건 순서를 뒤집고 정책 쌍을 유지한다.
요청량은 시간 warmup 중앙값으로 뭉개지 않고 매 process의 원시 값·일치/차이를 보존한다. 불일치는 숨기지 않는다.

ID와 값, 삽입 위치/삭제 ID/reverse/clear/재삽입은 기존
[history 규약](HYBRID_ROW_HISTORY_PROTOCOL.md)과 같다. 문자열은 다음 두 profile을 분리한다.

| profile | 초기 title | 삽입 title | 재삽입 title |
|---|---|---|---|
| short-ascii | Item {i} | Added | Item new |
| long-utf8 | 가 64회 + 공백 + {i} | 나 64회 + ` added` | 다 64회 + ` new` |

long title의 UTF-8 byte 수를 검증하고 native coverage에서 실제 할당 경로 도달을 확인한다.
길이만 보고 SSO/heap 요청을 대신 판정하지 않는다. data oracle은 profile별 전체 ID/title/value와 순서를 보존한다.

공통 operation은 input_build→owner_construct→initial_validate→input_release→history_reserve다.
owner_construct가 기존 생성자의 인자를 소비하면서 입력 저장소를 해제해도 해당 allocation ID는 유지된다.
input_release는 남은 입력만 해제하며 실제 이벤트가 없으면 빈 구간으로 남긴다.
각 phase는 필요한 mutate→capture→evict→observe 순서다. 마지막은 owner_release→history_release다.
event/문자열 입력 생성도 해당 observed operation 안에서 수행해 모델로 이동하는 버퍼가 미관측 상태로 유입되지 않게 한다.
observe에서는 const 데이터/정확한 history step ID를 확인하며 측정 대상 모델을 복사하지 않는다.

| scenario | phases | 캡처/제거 |
|---|---|---|
| value | initial→updated→idle | 총2개 버전, limit4에서도 최대2개. limit1 updated에서 제거 |
| structure | initial→inserted→reversed→erased→cleared→reinserted→idle | 빈 clear 버전 포함6개. limit4의 clear/reinsert에서 제거 |

limit0에는 capture/evict operation 자체가 없다. idle은 새 버전이 아니다. FIFO는 capture 직후 limit+1개를
잠깐 보유할 수 있어 그 transient peak도 포함한다. owner 종료 후에도 root가 남아 있다면 history_release까지
live가 유지될 수 있다. lifetime 이동을 leak으로 단정하지 않되 최종 수지는 반드시0이어야 한다.

## 후속 native 관측자의 구현 계약과 gate

독립 target에만 전역 new/delete 교체를 연결한다. 기존 시간 target에는 관측자를 링크하거나 allocation
flag를 전파하지 않는다. 기본 모델/제품 API를 승격하지 않는다. 구현 순서는 다음과 같다.

1. scalar/new[]·정렬·nothrow와 sized/unsized delete를 호환 구현하고 같은 성공 요청을 forwarding 중 두 번 세지 않는다.
   null delete는 새 free 이벤트가 아니다. alignment·zero-size·배열 cookie/인자·실패/constructor throw cleanup·new-handler 동작은 native canary로 확인한다.
2. 관측 전 C heap/static 저장소로 고정 크기 pointer ledger/event buffer를 준비한다. hook 내부에서 동적 STL 자료구조나
   로그를 할당하지 않는다. 실제 capacities/high-water를 출력하고 초과/재진입/드롭은 즉시 실행 무효로 기록한다.
3. allocation ID는 단조 증가하며 주소가 재사용돼도 새 ID를 부여한다. ASLR 주소를 비교 키로 출력하지 않는다.
   free는 원래 기록에서 바이트/family를 찾아 해제 당시 operation과 연결한다. sized-delete 값은 보조 metadata다.
4. allocation hook은 active operation에서 생긴 대상 요청만 등록한다. 등록 블록의 free는 active 밖에서도 검사해
   놓치지 않으며 선언되지 않은 구간에서 해제되면 무효다. 측정 thread를 고정하고 cross-thread·unknown/double free를 진단한다.
   관측 전에 생긴 untracked pointer 및 출력/관측자 블록은 구분해 집계 누락을 숨기지 않는다.
5. 인위적 작은 capacity·실패 주입으로 overflow/실패/정렬·포인터 재사용·최종 수지 gate를 검증한다.
   실제 short/long 문자열·Table/Row/control-block 경로 도달도 점검한다. 가정만으로 coverage 통과를 선언하지 않는다.
6. 별도 correctness/control 실행에서 현재·보존 모델 데이터와 전체 Frame, owner 종료 뒤 화면/해제를 검증한다.
   measured 실행에는 추가 root/weak row observer·모델 사본/재생을 넣지 않는다. const 데이터 hash/profile I/O는
   관측 구간 밖에서 수행하고 observer의 이벤트/메모리가 대상 통계에 섞이지 않도록 canary로 검증한다.
7. raw 이벤트→수지 재계산·실제 바이너리/명령/source/compiler/fixture hash·coverage receipt를 모두 연결한 뒤 pilot을 판정한다.
   관측 실행의 시간은 성능 결론에 사용하지 않는다. 시간 비교는 기존 counter-free target의 별도 반복군에서만 한다.

전역 교체 자체가 allocator 경로/동작과 관측 부하에 영향을 줄 수 있다. 두 정책을 같은 구현으로 비교해도
제품 allocator의 실제 힙 사용량과 같다고 주장하지 않는다. 이 gate가 남아 **규약 완료 ≠ native probe 완료**다.

## 이벤트 검증과 이번 작업의 완료 판정

검증기는 순서가 고정된 operation별 allocate/free 이벤트를 받아 요청 바이트 수지·transient peak를 다시 계산한다.
성공 allocate는 id/bytes/family/alignment, free는 id/family/optional supplied_size를 갖는다.
잘못된 필드/순서/ID·double free·family 불일치·비정수/음수/overflow·최종 미해제·가짜 통계를 거부한다.
요청0도 블록 수가 남으면 최종 수지 실패다. 현재 CLI의 ledger는 **synthetic-contract origin만 허용**한다.
후속 native collector는 검증기뿐 아니라 앞의 실제 hook coverage/provenance도 검증해야 한다.

합성 canary는64 요청→32 추가→64 해제→owner 종료→history32 해제의 peak96을 검증하고 double free,
누락 free·가짜 peak·bool 통계를 거부한다. 이는 실제64/32 byte 모델을 관측했다는 뜻이 아니다.
이번 완료 조건은72개 조건/216개 계획의 순서·profile별 독립 데이터·측정 범위·수지 의미·native gate를 고정하고
검증기의 정상/부정 검사를 통과하는 것이다. **후속 작업은 native 관측자·수지 검증 probe 구현/검증 — 착수대기**다.

```powershell
python tests/test_hybrid_row_memory.py
python tools/hybrid_row_memory.py --output out/memory-protocol-validation.json
```

출력 파일은 덮어쓰지 않는다. 순수 layout·일반 중첩 수명·State/Layout/Rendering 대안·통제 작성/진단 비교는
계속 남아 있다. 이 문서/합성 검증만으로 실제 메모리 절감률·일반 성능·P2-12/G2를 판정하지 않는다.
