# P2-12 native 할당 관측자·수지 probe 규약

등록일: **2026-11-17 · Asia/Seoul**. [기계 규약](../../fixtures/allocation-observer.json) ·
[상위 모델 메모리 규약](HYBRID_ROW_MEMORY_PROTOCOL.md).
이번 범위는 **Windows/MSVC 전용 저수준 native canary**다. Model/History 메모리 host 연결과72조건216process
pilot은 후속이다. 기존 모델 메모리 v1 규약/합성 검증은 그대로 보존하며 이 별도 단계와 구분한다.

## 연결과 기록

`GUI_BUILD_ALLOCATION_OBSERVER_STUDY=ON`일 때 `gui_allocation_observer` 하나에만 전역 new/delete
교체를 연결한다. [구현](../../prototypes/common/allocation_observer.cpp) ·
[native driver](../../prototypes/common/allocation_observer_main.cpp).
다른 시간/정확성 target에는 소스를 추가하거나 macro를 전파하지 않는다. IPO를 끄고 `/GL-`를 지정한다.
overload 도달 canary는 volatile 함수 포인터로 명시 호출해 new-expression allocation elision을 피한다.
별도 실제 C++ 객체/배열 표현식 canary로 constructor/부분 배열 cleanup·cookie와 정렬을 확인한다.

scalar/new[]·aligned scalar/array·nothrow, sized/unsized/정렬/nothrow placement-cleanup delete를 구현한다.
nothrow forwarding은 성공 요청을 한 번만 기록한다. new(0)는 backing에 최소1byte를 요청해도
ledger에는 요청0/블록1이다. null delete는 allocation free 이벤트가 아니다. deallocation 바이트는 저장한
원래 요청량이고 sized-delete 값은 보조 metadata다. array cookie와 STL 정렬 공간은 받은 요청 크기에 포함한다.

backing은 malloc/free와 _aligned_malloc/_aligned_free다. 이 교체 자체가 제품 allocator 경로와 관측 부하를
바꿀 수 있다. 요청 바이트가 CRT usable size/heap/프로세스 memory라는 의미는 아니다. 시간 수치를 비교하지 않는다.

pointer registry8,192개·event buffer32,768개는 정적 저장소이며 측정 요청량에서 제외한다. 실제 sizeof와
논리/물리 capacity·high-water/dropped 등을 출력한다. hook은 동적 STL/로그를 만들지 않는다. atomic lock과
trivial thread-local 재진입 guard로 보호하며 thread ID는 실제 Win32 ID로 검사한다.
operation 이름은 고정 문자열이며 해당 session 출력이 끝날 때까지 유효해야 한다.

관측 밖의 new도 pointer registry에 excluded로 구분한다. active operation 중 성공한 요청만 새 측정 ID를
받는다. 등록 target의 free는 operation 밖에서도 감지하며 out-of-scope로 무효화한다. excluded 블록을
operation에서 지워도 target free로 더하지 않는다. ID는 session 안에서 단조 증가하고 주소 재사용과 구분한다.
session 종료 후 출력은 frozen 통계를 읽으며 출력 메모리를 target에 더하지 않는다. 이전 target live가
남아 있으면 다음 session을 시작할 수 없다. 실측 raw 주소는 출력하지 않는다.

성공 요청마다 allocated/live/peak·원래 allocation ID를 기록하고 free에서 ledger의 bytes를 차감한다.
입력/할당 실패·event/registry 한도·재진입/thread·잘못된 해제·counter overflow·최종 미해제는 fault다.
실패한 backing 시도는 성공 allocated에 더하지 않는다. new_handler는 lock/observer 내부 guard를 풀고
호출해 정상적인 handler 내부 할당을 observer 재진입과 구분한다. 실패가 복구돼도 비정상 시도 표시는 남긴다.

## 22개 canary와 검증 의미

| canary | 실제 경로/판정 |
|---|---|
| families | 네 family×throwing/nothrow×sized/unsized =16개 성공 요청/해제, aligned64 확인 |
| zero-null | 네 family의 요청0과 null delete4회. 요청량0이어도 성공 블록/해제 필요 |
| transient | 실제64+32 요청이 겹쳐 peak96, 원래64 해제 뒤32 유지, 최종 해제 |
| array-expressions | 일반/정렬 배열·nothrow 배열과 부분 생성 실패 정리. cookie 포함 원래 요청/해제 연결 |
| constructor-cleanup | 일반/정렬·throwing/nothrow new의 생성자 예외 정리4회 |
| failure | 네 family의 backing 실패 주입, throwing bad_alloc/nothrow null·실패8시도 표시 |
| handler-retry / handler-throw | 재시도와 handler 자체 예외. handler 내부 정상 할당은 재진입 아님 |
| pointer-reuse | 고정 test backing으로 같은 주소를 두 번 제공, 서로 다른 ID1/2 확인 |
| unknown-free / double-free / family-mismatch | 실제 잘못된 delete 대신 registry 검사 seam으로 해당 fault 검증 |
| out-of-scope | 실제 target free를 operation 밖에서 수행해 이벤트를 별도 표시 |
| ledger-capacity / event-capacity | 논리 capacity1 주입. registry 초과 또는 event drop을 무효로 표시 |
| reentry / thread | hook 내부 재진입 주입, 실제 다른 Win32 thread의 할당/해제 진단 |
| counter-overflow | checked-add에 UINT64_MAX+1을 주입. 거대 실제 할당 없이 overflow 진단 |
| stl-buffers | 짧은 문자열·192byte UTF-8 append·vector 요청/재할당/해제 관측 |
| shared-control-block | make_shared 객체/관리 블록 요청, strong 해제 뒤 weak 보존, 마지막 weak 해제 |
| exclusion | 관측 밖32 요청/해제와 관측 안8 요청을 분리해 target 요청량8 확인 |
| unbalanced | 실제8 요청을 session 끝에 남겨 미해제 진단. 출력 뒤 안전하게 정리 |

pointer reuse/failure/capacity/reentry/counter 검사에 주입을 쓴다. unknown/double/family는 registry seam을
검사하므로 undefined delete 표현식이나 실제 double free를 실행하지 않는다. 각 case에 injection 여부와
expected fault를 기록한다. 기대 fault13개는 유효 메모리 sample로 승격하지 않는다. 양성9개에는
강제 pointer reuse가 포함되므로 정상 제품 allocator의 주소 재사용 통계로 해석하지 않는다.

같은 exe를 새 process3회 실행해 **66 canary(양성27·기대 fault39)**를 보존한다. native driver의
assertion/exit code와 [Python 검증기](../../tools/allocation_observer.py)의 독립 event replay를 함께 사용한다.
누락/중복/순서·fault 숨김·family/alignment·가짜 bytes/peak·bool·제외/실패 통계·잘못된 STL 수명을 거부한다.
균형 잡힌 stream은 상위 검증기의 할당/해제 수지·phase/session peak를 재계산하고 derived 통계를 보존한다.
out-of-scope·drop·미해제 stream은 의도적으로 불완전해 정상 stream으로 재생하지 않고 고정 부정 canary로 검사한다.

실제 STL의 문자열 capacity/control block 요청량은 hardcode하지 않는다. 버전/ABI와 원시 이벤트로 보존한다.
테스트의 native 기준 JSON은 parser 부정 검사용이다. 실제 출처 증거는 별도 source/exe/명령/receipt/profile
SHA-256으로 묶인 새 process 기록이다. JSON 검증만으로 실제 overload 도달을 입증하지 않는다.

## 완료 범위와 다음 단계

현재 완료 단위는 전용 관측자·저수준 수지 canary다. 기존 시간 target의 generated Release 소스/정의/링크
분리를 확인하고 전체 회귀를 통과해야 한다. `model_memory_observed:false`, process memory/timing은 null이다.
Model/input/validation/history 연결·short/long 실제 모델 데이터/Frame/history 동등성·최종 해제 수지는
**다음 작업 — 착수대기**다. 그 gate 뒤72조건216process 모델 메모리 pilot을 진행한다.
관측자의 STL canary는 실제 모델 전체의 도달/수명 검증을 대신하지 않는다. G2/제품 API/일반 성능 순위는 미판정이다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_ALLOCATION_OBSERVER_STUDY=ON
cmake --build out/authoring-contract --config Release --parallel 2
python tests/test_allocation_observer.py
python tools/allocation_observer.py --build out/authoring-contract --output out/allocation-observer-validation
```

출력은 덮어쓰지 않는다. SDK/경쟁 framework/전경 창 없이 실행한다. Windows/MSVC 외 플랫폼과 일반 allocator
replacement 라이브러리로서의 호환성은 이번 제한 범위에서 보장하지 않는다.
