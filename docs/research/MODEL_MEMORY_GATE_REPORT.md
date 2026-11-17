# P2-12 모델 메모리 연결·정확성 gate 결과

실행일: **2026-11-17 · Asia/Seoul**. 소스 기준: `aec64be`(연결 구현 `3ed73eb`).
**기존 Model/input/validation/History의 native 메모리 연결과 정확성 gate를 완료**했다.
전체 **CTest100개·Python356개**가 통과했다. 72개 조건에서 관측72 + control72 = **새 process144개**를 실행했다.
control의 현재 Frame360개·history Frame540개, 합계 **전체 Frame witness900개**를 oracle과 대조했고
기존 List의 실제 reference Frame360개도 C++에서 추가 비교했다. 모든 관측 조건의 마지막 target live blocks/bytes가0이었다.
**조건별 3회·216process 메모리 pilot은 아직 미실행**이며 이번1회 연결 gate와 섞지 않는다.
[규약·명령](MODEL_MEMORY_GATE_PROTOCOL.md) · [기계 규약](../../fixtures/model-memory-gate.json) ·
[전체 gate 기록](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-gate-native-01/summary.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-gate-audit-01.json)

## 실제 연결과 관측 범위

[같은 host](../../prototypes/common/model_memory_main.cpp)의 whole/shared×observed/control 실행 파일4개를 추가했다.
observed는 기존 Model과 History를 그대로 사용한다. stack optional owner/input부터 초기 validate/set 임시 요청,
transaction copy/edit/validate/게시와 stage 소멸·capture/eviction·owner/history 해제를 실제 관측자에 연결했다.
입력 생성에서 모델로 옮긴 문자열과 저장소도 같은 allocation ID로 끝까지 추적했다. 컨테이너/문자열 타입을
계측용 pmr로 바꾸거나 pointer 수/sizeof를 실제 요청 바이트로 대체하지 않았다.

관측 지표는 **intercepted C++ requested bytes**다. View owner/Styles/Frame/handler·stack inline 공간·관측자/
출력·직접 malloc/OS/CRT metadata/GPU는 이 값이 아니다. 교체 allocator backing의 영향도 있어 UI 전체나
제품 allocator의 heap footprint·프로세스 RSS와 같다고 주장하지 않는다. process_memory_bytes/timing_ms는 null이다.

각 phase의 current와 남은 history 데이터는 실제 모델의 const 참조에서 관측 구간 밖으로 직접 직렬화했다.
관측 실행에는 추가 Model/Frame/root 사본·weak row·별도 렌더링이 없다. observe 구간은 실제 할당/free 이벤트가
없어야 한다. 같은 raw 요청/해제 이벤트로 누계/live·블록·phase/session peak를 다시 계산해 native 총계와 대조했다.

## 현재·과거 데이터와 원래 List 대조

72조건은 size8/32/128×value/structure×보존0/1/4×short-ascii/long-utf8×whole/shared다.
각 조건에서 observed/control을 한 쌍으로 실행했다. 전체 ID/title/value·순서·보존 step과 owner 종료 후 상태를
독립 oracle에 타입까지 대조했다. 모드별 상태432개가 일치했다. clear의 빈 버전과 같은 ID의 새 title/value,
limit+1 순간 보존 뒤 FIFO 제거, idle의 무캡처도 등록 순서를 유지했다.

control은 관측자를 링크하지 않는다. isolated transaction의 전체 Frame을 별도로 만든 기존 List의 실제
Increment callback/structural API Frame과 C++에서 비교했다. 최초 Frame 사본의 불변과 owner 종료 뒤
handle 거부, 각 phase 및 owner 종료 뒤 history 모델의 원래 step/event 재생도 통과했다. 실제 구성된 Frame은
isolated current360 + reference360 + history540 =1,260개이며 profile에는 current/history witness900개를 보존했다.
이 추가 Model/Styles/View/Frame·weak handle 검사를 관측 통계에 섞지 않았다.

## 수지·도달 검증과 제한된 기록 예시

input_build/owner_construct/initial_validate는 모든 관측 조건에서 실제 성공 요청에 도달했다. history가 있으면
reserve와 최종 release의 실제 요청/free를 확인했고, disabled history에는 reserve 요청이 없었다.
모든72개 조건에서 allocated=freed·target live blocks/bytes0, fault/drop/실패/reentry/thread/out-of-scope0을 확인했다.
보존 한도0은 owner_release 시 target live0이고 한도1/4는 history를 해제할 때까지 live가 남았다.
36개 short/long 짝 모두 long의 누적 요청량이 더 컸다. 이는 문자열/보존 조건의 실제 도달 검사이며 일반 절감률 판정이 아니다.

다음은 가장 큰 등록 크기128·history4·long-utf8의 **한 번 gate 기록**이다. 단위는 requested bytes다.
입력 생성/검증의 임시 요청과 FIFO reserve·transaction/capture/제거/해제를 모두 포함한다.
반복3회 통계나 UI 전체 메모리의 비교 표가 아니다.

| scenario | 방식 | 누적 성공 요청 bytes | session peak live bytes | owner 종료 뒤 live bytes | 최종 live bytes |
|---|---|---:|---:|---:|---:|
| value | whole-model | 274233 | 116053 | 71918 | 0 |
| value | shared-rows | 173037 | 50736 | 42480 | 0 |
| structure | whole-model | 487929 | 216066 | 72478 | 0 |
| structure | shared-rows | 196187 | 54944 | 42888 | 0 |

버전별 old root·문자열·검증 임시 자료·STL 정렬/관리 블록의 효과가 섞인 범위다. 원인별 바이트를 임의로
나누거나 이 표로 일반 정책을 선정하지 않았다. 모든 조건의 operation별 요청/free/live/peak와 raw ID 이벤트는
summary의 job statistics와 각 profile에 보존했다. 다음216process pilot에서 회차별 일치/차이를 확인한다.

## 회귀·원본 보존과 링크 분리

새12개 Python test는 데이터/버전·전체 Frame/수명·observer 혼입·실제 도달·fault/가짜 peak/누락 해제·
잘못된 operation/출력 덮어쓰기·pilot 승격/조건 누락을 거부했다. 전체 CTest 실행 안에서 gate144process와
저수준 관측자 회귀3process/66canary가 모두 통과했다. **그 원본을 bytes 그대로 복사해 보관했고 재실행하지 않았다.**
[CTest 원본과 보관 연결](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-gate-archive-01.json) ·
[저수준 canary 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-gate-observer-regression-01/summary.json)

MSVC19.44.35228.0·Windows x64·Release·parallel2, SDK/경쟁 framework OFF·전경 창 없이 검증했다.
**116개 C++ project**의 생성된 Release 소스/정의/옵션을 확인했다. 관측자 cpp/flag는 기존 canary1개와
관측 host2개에만 있었고 control2개와 기존 시간 target에는 없었다. 네 새 target은 IPO OFF·/GL-이고 copy/scope
counter가 없다. source/commit·정확한 case/모드/명령·실제 exe·receipt/profile SHA-256을 연결하고 데이터/통계/
원본 bytes를 재검사했다. style/tokens와 generated 입력/compiler 자료도 보존했다.
[링크 분리](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-gate-isolation-01.json) ·
[구성](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-gate-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-gate-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-gate-contracts-01.json)

## 다음 단계와 상위 작업이 남은 이유

[상세 로드맵](../ROADMAP_STATUS.md#p2-12)에 이번 모델 연결·정확성을 **완료**로 표시했다.
다음은 **초기/보존 모델 메모리 pilot — 착수대기**다. 등록72조건×새 process3회=216개를 별도로 실행해
원시 요청량/수지의 회차별 재현과 차이를 보존한다. 이번 관측72개를3회 pilot으로 세지 않는다.
요청 바이트의 범위·교체 allocator 영향·긴 문자열/정해진 보존 한도만 다룬 한계도 함께 판정한다.
순수 layout·일반 중첩 수명·State/Layout/Rendering 대안·통제 작성/진단 비교가 남아 P2-12/G2/제품 기본 정책은 미완료다.
