# P2-12 모델 메모리 연결·정확성 gate 규약

등록일: **2026-11-17 · Asia/Seoul**. [기계 규약](../../fixtures/model-memory-gate.json) ·
[상위 메모리 범위](HYBRID_ROW_MEMORY_PROTOCOL.md) · [저수준 관측자](ALLOCATION_OBSERVER_PROTOCOL.md).
이번 단계는 기존 Model/input/validation/History를 native 관측자에 연결하고 동등성과 실제 최종 해제를
검증하는 **1회 gate**다. 조건별 메모리3회 반복·216process pilot은 이 gate 뒤의 별도 단계다.
이전 protocol-only v1 산출물은 그대로 보존하고 현재 연결 단계를 이 별도 case ID로 구분한다.

## 네 실행 파일과 실제 포함 범위

GUI_BUILD_MODEL_MEMORY_STUDY는 row history와 allocation observer study를 명시적으로 요구한다.
whole/shared×observed/control의 실행 파일4개를 [같은 host](../../prototypes/common/model_memory_main.cpp)로 만든다.
observed 두 개에만 allocation_observer.cpp와 GUI_ALLOCATION_OBSERVER_STUDY/GUI_MODEL_MEMORY_OBSERVED를
연결한다. control과 기존 시간 target에는 관측자를 연결하지 않는다. 양쪽 모두 copy/scope counter를 금지한다.
기존 Row/Model/History의 allocator·문자열·컨테이너 타입은 변경하지 않는다.

observed는 stack optional Model/History와 입력 vector를 사용한다. 포함되는 것은 기존 모델의 C++ 요청
바이트다. View owner/Styles/Frame/handler·출력·관측자 저장소·stack inline 공간·직접 malloc/OS/CRT metadata는
이 지표가 아니다. control은 같은 isolated transaction에 더해 기존 List/View를 만들지만 allocator 관측을 하지 않는다.
교체 new/delete는 malloc/aligned malloc backing이므로 제품 heap footprint·process memory·RSS와 혼동하지 않는다.

## 고정 조건과 operation

상위 규약의 size8/32/128×value/structure×history0/1/4×short-ascii/long-utf8×whole/shared =72개 조건을
사용한다. 각 조건마다 observed 다음 control을 새 process로 실행해 **144process**다. 반복3회가 아니다.
long title은 가/나/다64회와 고정 suffix를 사용하며 전체 UTF-8 ID/title/value를 독립 oracle과 대조한다.

공통 operation 순서는 input_build→owner_construct→initial_validate→input_release→history_reserve다.
입력 vector/문자열 생성도 관측 안에 둔다. 생성자가 이동한 문자열과 입력 저장소 해제는 원래 allocation ID로 추적한다.
owner는 기존 Model 생성자 그대로이고 initial_validate는 실제 validate_rows/set 임시 요청을 포함한다.

각 phase의 필요한 mutate는 Model next=*owner→실제 increment/structural→validate→nothrow move 게시→
임시 stage 소멸이다. 기존 View::Owner::mutate와 같은 도메인 transaction이며 callback/handler 메모리는 제외한다.
capture는 초기/각 성공 변경 뒤, observe 전에 수행하고 limit 초과 시 별도 FIFO eviction을 수행한다.
idle은 mutation/capture가 없고 limit0에는 capture/evict operation 자체가 없다. reserve(limit+1)와 잠깐
초과한 버전의 peak도 실제 이벤트에 포함한다. 빈 clear 모델도 하나의 보존 버전이다.

observe operation은 shape/보존 한도만 확인해 할당/free가 없어야 한다. 구간 밖에서 실제 모델의 const
참조로 current/history 데이터를 바로 JSON에 기록한다. observed에는 추가 Model/Frame/root 사본·weak row
observer·별도 화면 재생을 만들지 않는다. 이 출력의 할당은 excluded이며 target free가 구간 밖으로 새면 실패다.
마지막은 owner_release→구간 밖의 owner 종료 후 history 데이터 확인→history_release다. 최종 target live
blocks/bytes0·allocated=freed, fault/drop/reentry/thread/out-of-scope/실패 시도0을 모두 요구한다.

## 관측 없는 control과 전체 화면

control은 같은 isolated Model/History를 실행하며 별도로 기존 List를 실제 callback/structural API로 변경한다.
매 phase isolated Model의 새 View가 만든 전체 Frame을 기존 List의 실제 Frame과 C++에서 비교한다.
최초 Frame 사본은 변경과 owner 종료 뒤에도 같은 wire여야 하고 기존 owner의 handle은 종료 뒤 거부돼야 한다.
각 phase와 owner 종료 뒤 남아 있는 모든 history Model을 원래 step/event로 재생해 전체 Frame을 기록한다.
이 Model 사본·Styles 재읽기·reference List·weak handle 검사는 control에만 있으며 관측 지표에 섞이지 않는다.

[Python 검증기](../../tools/model_memory_gate.py)는 각 profile의 current/보존 버전 순서·전체 데이터,
모든 current/history Frame을 독립 oracle과 타입까지 대조한다. 두 모드의 데이터도 조건별로 짝지어 대조한다.
control의 실제 reference/native frame 수·style revision/attempt/success1·수명 검증 flag도 확인한다.
control에 observer가 나타나거나 observed에 Frame/추가 control 지표가 나타나면 거부한다.

한 번의 gate에는 control current Frame360개·history replay Frame540개가 있고, 기존 List reference Frame360개를
C++에서 추가 대조한다. 전체 Frame witness는900개, reference까지 포함한 실제 Frame 구성은1,260개다.
이 숫자를144개의 독립 프로세스/반복 표본과 혼용하지 않는다. 두 모드의 데이터 상태는 각각432개다.

## 할당 도달·수지·출처 판정

observed의 실제 input_build/owner_construct/initial_validate에서 성공 요청이 있어야 한다. history가 있으면
reserve와 final release의 실제 요청/free도 확인한다. Shared capture에 new가 없을 수 있고 빈 모델의 copy도
요청0일 수 있으므로 모든 operation에 가짜 양수 기준을 강제하지 않는다. 포인터 수/sizeof로 바이트를 예측하지 않는다.
full raw 이벤트를 상위 ledger 검증기로 재생해 누계/live blocks/bytes·구간 진입 baseline·phase/session peak와
최종 수지를 재계산한다. native 총계와 일치해야 하며 실제 관측자 high-water·capacity/제외 수지도 보존한다.

source/commit·정확한 size/scenario/history/text/모드·실제 exe/명령/receipt/profile SHA-256과 generated
Release 소스/정의/옵션을 연결한다. 자료 누락/중복/재정렬·가짜 peak/합계·bool/음수/overflow·잘못된 보존
수명/Frame·누락 해제·관측자 혼입·기존 파일 덮어쓰기를 거부한다. compact profile은 native stdout의 UTF-8
원본 bytes 그대로 보존하고 별도 verify_results로 데이터/통계/출처를 다시 검사한다.

## 이 단계의 완료와 다음 작업

완료 기준은72조건144process의 데이터/Frame 대응·실제 Model/History 할당 도달·owner/history 최종0 수지·
저수준 canary 회귀와 기존 시간/control target의 링크 분리다. source를 고정한 전체 CTest 실행 안의 gate
기록을 그대로 보관할 수 있으며 통과한 같은 gate를 증거 수집 때문에 반복할 필요는 없다.

다음은 **초기/보존 모델 메모리 pilot — 착수대기**다. 계획한72조건×새 process3회=216개를 별도 실행해
각 회차 요청량/최종 수지와 차이를 원시 자료로 보존한다. 이1회 gate를3회 pilot으로 표시하지 않는다.
조건별 데이터가 있어도 이 단계만으로 일반 메모리/성능 우열·기본 정책/G2를 판정하지 않는다.
process memory/timing은 null이다. 순수 layout·일반 수명·State/Layout/Rendering·통제 작성/진단 비교도 후속이다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_MODEL_MEMORY_STUDY=ON
cmake --build out/authoring-contract --config Release --parallel 2
python tests/test_model_memory_gate.py
python tools/model_memory_gate.py --build out/authoring-contract --output out/model-memory-connection
```

전제 study 옵션이 ON인 기존 authoring-contract 설정을 사용한다. 출력은 덮어쓰지 않는다. Windows/MSVC
전용이며 SDK/경쟁 framework/전경 창을 사용하지 않는다. 원래 모델과 입력/callback 시스템 전체의 메모리 비교가 아니다.
