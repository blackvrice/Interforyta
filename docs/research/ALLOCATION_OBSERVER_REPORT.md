# P2-12 native 할당 관측자·수지 probe 결과

실행일: **2026-11-17 · Asia/Seoul**. 구현 소스: `e84c13c`.
**전용 native 할당 관측자와 저수준 수지 canary를 완료**했다. 전체 **CTest98개·Python344개**가 통과했다.
새 process3회에서 **22개 canary×3 =66개(양성27·기대 fault39)**를 검사했다. 세 process의 profile이 모두
일치했고 native assertion/exit와 Python 이벤트 재계산이 통과했다. **모델 메모리 host 연결과216process pilot은 미실행**이다.
`model_memory_observed:false`, process memory/timing은 null이며 canary 바이트를 모델 메모리 결과로 바꾸지 않는다.
[규약·명령](ALLOCATION_OBSERVER_PROTOCOL.md) · [기계 규약](../../fixtures/allocation-observer.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-17/allocation-observer-audit-01.json) ·
[새 process 기록·재계산 통계](../../benchmarks/results/authoring-prototypes/2026-11-17/allocation-observer-native-01/summary.json)

## 구현과 출처

[관측자](../../prototypes/common/allocation_observer.cpp)는 전용 exe에만 전역 new/delete를 교체한다.
scalar/array/aligned·nothrow와 sized/unsized/정렬/placement-cleanup delete를 지원하고 forwarding 중 같은
요청을 두 번 세지 않는다. new(0)는 실제 성공 요청0/블록1로, null delete는 별도 통계로 남긴다.
backing은 malloc/free 및 _aligned_malloc/_aligned_free이며 제품 allocator 자체의 heap footprint를 재지 않는다.

pointer registry8,192·event buffer32,768은 정적 저장소다. 이번 실제 sizeof는 **2,163,432 bytes**이며
관측 요청 바이트에서 제외했다. 이는 프로세스 RSS/private bytes 수치가 아니다. hook 내부 동적 STL/로그
할당을 피하고 atomic lock·trivial thread-local 재진입 guard·실제 thread ID로 보호한다. operation 밖 new도
excluded로 구분하며 target free는 관측 밖에서도 감지한다. frozen session 출력은 target 통계에 섞지 않는다.

[driver](../../prototypes/common/allocation_observer_main.cpp)는 overload 도달을 volatile 함수 포인터로
확인한다. 별도 실제 C++ 객체/배열 생성도 검사해 cookie·정렬·부분 생성 실패 정리를 검증했다. native
assertion이 실제 주소 정렬과 강제 재사용·constructor/handler 동작을 확인하며 raw 주소는 JSON에 출력하지 않는다.
[검증기](../../tools/allocation_observer.py)는 source/명령/exe/fixture/receipt/profile SHA-256과 native 종료 상태를
연결한 뒤 raw 이벤트의 ID/family/바이트·수지/peak와 고정 canary 의미를 다시 검사한다. JSON만으로 출처를 증명하지 않는다.

## 실제 canary 기록

다음은 첫 process의 기록이다. 세 process가 동일했다. 바이트 단위는 **intercepted C++ requested bytes**다.
양성9개와 기대 fault13개를 구분한다. 기대 fault는 정상 메모리 sample이 아니며 진단이 예상대로 발생했는지 검증한다.

| canary | 판정 종류 | 성공 alloc 수 | free 수 | peak 요청 bytes | 종료 live bytes |
|---|---|---:|---:|---:|---:|
| families | 양성 | 16 | 16 | 24 | 0 |
| zero-null | 양성 | 4 | 4 | 0 | 0 |
| transient | 양성 | 2 | 2 | 96 | 0 |
| array-expressions | 양성 | 6 | 6 | 256 | 0 |
| constructor-cleanup | 양성 | 4 | 4 | 64 | 0 |
| failure | 기대 fault 256 | 0 | 0 | 0 | 0 |
| handler-retry | 기대 fault 256 | 2 | 2 | 12 | 0 |
| handler-throw | 기대 fault 256 | 0 | 0 | 0 | 0 |
| pointer-reuse | 양성 | 2 | 2 | 16 | 0 |
| unknown-free | 기대 fault 32 | 0 | 0 | 0 | 0 |
| double-free | 기대 fault 64 | 1 | 1 | 8 | 0 |
| family-mismatch | 기대 fault 128 | 1 | 1 | 8 | 0 |
| out-of-scope | 기대 fault 16 | 1 | 1 | 8 | 0 |
| ledger-capacity | 기대 fault 1 | 2 | 2 | 16 | 0 |
| event-capacity | 기대 fault 2 | 1 | 1 | 8 | 0 |
| reentry | 기대 fault 4 | 1 | 1 | 8 | 0 |
| thread | 기대 fault 8 | 1 | 1 | 8 | 0 |
| counter-overflow | 기대 fault 512 | 0 | 0 | 0 | 0 |
| stl-buffers | 양성 | 7 | 7 | 394 | 0 |
| shared-control-block | 양성 | 1 | 1 | 80 | 0 |
| exclusion | 양성 | 1 | 1 | 8 | 0 |
| unbalanced | 기대 fault 1024 | 1 | 0 | 8 | 8 |

transient의64/32 요청과 peak96은 이번에는 실제 new/delete 경로에서 관측했다. 이전 합성 canary와 같은
모양이지만 여전히 모델 Row/Table의 메모리 크기를 측정한 결과는 아니다. 구간 진입 live와 transient peak는
원시 이벤트에서 다시 계산해 summary의 ledger_statistics에 보존했다.

shared-control-block은 strong 해제 뒤에도 weak가 관리 블록을 보유해 free 이벤트가 없었고 마지막 weak
해제에서 원래 allocation ID를 지웠다. STL의 실제 요청량은 raw 기록으로 보존하며 다른 버전/ABI에 상수로
적용하지 않는다. stl-buffers의 UTF-8 문자열은192bytes이고 vector·문자열 재할당도 관측했다. 실제 모델의
문자열/validation/history 도달을 이 canary로 대신 검증했다고 주장하지 않는다.

exclusion은 관측 밖32 요청이 operation에서 해제되어도 target allocated8만 남음을 검사했다.
unbalanced는 session 종료 시8bytes를 실제 남겨 fault를 확인한 뒤 출력 후 안전하게 정리했다.
out-of-scope free는 정상 operation에 끼워 넣지 않고 별도 이벤트로 보존한다. drop/unbalanced stream은
정상 균형 stream처럼 재생하지 않으며 고정된 부정 canary로 검사한다.

## 주입과 observer 영향의 한계

failure/new-handler·capacity·재진입·counter overflow 및 pointer reuse에는 명시적인 test seam/backing 주입이
있다. unknown/double/family 오류는 실제 undefined delete 대신 registry 검증 경로로 검사했다. huge allocation이나
실제 정수 wrap을 일으킨 결과가 아니다. 강제 pointer reuse를 일반 allocator의 자연 재사용 통계로 취급하지 않는다.
실패한 backing 시도는 allocated에 더하지 않고 복구돼도 실패 표시를 유지했다. handler의 정상 할당을 관측자
재진입으로 잘못 분류하지 않도록 lock/내부 guard 밖에서 handler를 호출했다.

요청 바이트는 CRT usable size·metadata/rounding/fragmentation·프로세스/OS/GPU 메모리와 다르다.
교체 allocator 자체도 동작과 관측 부하에 영향을 줄 수 있다. native canary의 process wall time은 성능
sample이 아니며 기존 counter-free 시간 반복군과 합치지 않았다. 현재 지원은 Windows/MSVC 전용이다.

## 링크 분리와 회귀

생성된 Release의 소스/정의/compile 옵션을 **112개 C++ project**에서 확인했다. 관측자 cpp 두 개와
GUI_ALLOCATION_OBSERVER_STUDY는 gui_allocation_observer 하나에만 있었고 다른 모든 compiled project에는 없었다.
전용 target은 IPO OFF·/GL-이며 copy/scope counter flag가 없다. 기존 시간 target에 관측자 코드/flag를 전파하지 않았다.
[전체 project 분리 근거](../../benchmarks/results/authoring-prototypes/2026-11-17/allocation-observer-isolation-01.json)

12개 새 Python test는 fault 숨김·중복/재정렬/누락·family/alignment/sized/constructor·0byte 블록/재사용 ID·
가짜 peak/통계·제외 범위·weak 관리 블록 수명·출력 덮어쓰기·저장 자료/실제 명령/binary 재검증을 다뤘다.
MSVC19.44.35228.0·Windows x64·Release·parallel2, SDK/경쟁 framework OFF·전경 창 없이 전체 회귀가 통과했다.
[구성](../../benchmarks/results/authoring-prototypes/2026-11-17/allocation-observer-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-17/allocation-observer-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/allocation-observer-contracts-01.json) ·
[native 실행](../../benchmarks/results/authoring-prototypes/2026-11-17/allocation-observer-native-controller-01.json)

## 다음 구현과 미완료 이유

[상세 로드맵](../ROADMAP_STATUS.md#p2-12)에 저수준 native 관측자/canary를 **완료**로 표시했다.
다음은 **모델 메모리 probe 연결·정확성 검증 — 착수대기**다. 기존 Model/input/validation/history의 실제
할당/이동/free를 연결하고 short/long 데이터·현재/과거 Frame·owner/역사 root 해제 동등성과 최종0 수지를 검증한다.
그 gate 뒤72조건216process의 실제 모델 메모리 pilot을 진행한다. 이 작업에서는 model memory process0개다.
실제 모델 바이트·순수 layout·일반 중첩 수명·State/Layout/Rendering·통제 작성/진단 비교가 남아 P2-12/G2는 미완료다.
