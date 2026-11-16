# P2-12 모델 transaction 복사 계수 규약

등록일: **2026-11-16 · Asia/Seoul**. [기계 규약](../../fixtures/model-transaction-copy.json).
이전 [네 경로 규모 pilot](HYBRID_SCALE_REPORT.md)에서 dispatch에 혼합된 staging copy를 별도 실행으로 관찰한다.
Builder·DSL AST(shared)·DSL AOT(shared)·Hybrid의8/32/128 row를 사용한다. 최종 구조나 성능 순위는 판정하지 않는다.

## 계수 단위와 구현 경계

엔진의 실제 `T next = value`/`auto next = env`/`Model next = model` 바로 앞에서 attempts를 증가시키고,
정상 복사가 끝난 직후 copies와 복사된 payload의 논리 shape를 기록한다. callback/edit·검사·commit보다 앞이다.
세 엔진의 transaction 구현은 그대로 두고 공통 observer/DTO만 공유한다. 전용 실행 파일에서만
`GUI_MODEL_COPY_COUNTS`를 정의하며 기존 timing 파일과 일반 후보 실행에는 counter site를 컴파일하지 않는다.

| 계수 | 정확한 의미 |
|---|---|
| attempts | 등록 staging-copy 표현식에 도달한 횟수 |
| copies | 그 복사를 정상 완료한 횟수. 나중에 edit가 실패해도 포함 |
| records | 정상 복사된 모델이 포함한 collection record 수의 합 |
| fields | 해당 record의 논리 field 수 합. typed Card는 id/title/value3개, DSL은 실제 Record 크기 |
| scalars | collection 밖의 DSL `Environment.values` binding 수 합. typed vector/Hybrid 모델에는 이 binding이 없어0 |
| unclassified | payload shape 계수를 지원하지 않는 타입의 정상 staging copy 수. 이번 fixture는0이어야 함 |

records/fields/scalars는 복사한 데이터의 논리 shape이다. allocator 호출·C++ 객체/문자열 copy constructor의
총횟수·바이트·peak memory가 아니다. 입력 생성, `cards()` 조회 사본, callback 캡처/argument, Frame 복사,
AST evaluation scope의 복사는 범위 밖이다. shared evaluation을 사용해도 transaction staging copy는 남는다.
counter는 thread-local이며 각 등록 phase 직전에 reset한다. owner별 누적·동시성·재진입 통계는 제공하지 않는다.
실패한 copy constructor/메모리 할당을 주입하는 시험은 이번 범위 밖이다.

## 입력과 실패 복구

root/title+N개 metric/button을 만들고 마지막 ID의 실제 callback을 사용한다. 각 phase는7개의 전체
Frame을 보존해 기존 scale oracle과 대조한다. updated/idle만 마지막 값이 N이고 나머지는 N-1이다.

| phase | 동작·정상 완료 copy 기대값 |
|---|---|
| initial | 새 model/view와 초기 frame,0 |
| missing_handle | 없는 ID handle은 false,0 |
| typed_rejected | button에 외부 string 입력. Builder/DSL은 staging 전 거부0, Hybrid는 staging 후 거부1 |
| missing_id_rejected | 유효한 increment action에서 없는 domain ID 조회,1 |
| partial_write_rejected | 전용 hook이 사본의 마지막 값을 변경한 뒤 명시적 오류,1 |
| incremented | 정상 마지막 ID callback,1 |
| idle | 추가 변경 없이 frame 생성,0 |

세 거부에서 원본 model과 prepared frame bytes가 같아야 한다. 그 후 정상 callback이 성공해야 한다.
초기 Frame 값은 갱신/owner 종료 후에도 유지되고 저장한 event는 owner 종료 후 false여야 한다.
teardown은0 copy다. partial-write hook은 `GUI_MODEL_COPY_STUDY` 전용으로 일반 후보에는 들어가지 않는다.
AST frontend1/interpreted7, AOT compiled7, Hybrid native7/style load1은 실제 객체의 실행 통계로 확인한다.

## 계측 대조와 수집

각 size×mode에 `counts`와 `control`을 순차 실행한다. control은 같은 시험 hook/입력/host를 사용하지만
counter site를 정의하지 않으며 모든 counter는 null이다.0으로 대체하지 않는다. 두 probe와 네 후보의
전체 frame이 같아야 한다. **새 process24개·168 frame·rollback 확인72회**다.
counts12개에서 정상 staging copy는39회, records2,184/fields6,552/scalars396이어야 한다.
이는 사전 고정한 fixture의 검증값이며 실행 파일은 기대값을 출력하지 않고 실제 site를 관찰한다.
두 probe 모두 timings:null/allocation_bytes:null이다. 계측 실행을 timing 통계에 섞지 않는다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_MODEL_COPY_STUDY=ON -DGUI_BUILD_DYNAMIC_LIST=ON -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_HYBRID=ON -DGUI_DSL_USE_SHARED_SCOPES=ON
cmake --build out/authoring-contract --config Release --parallel 2
python tools/model_transaction_copy.py --build out/authoring-contract --output out/model-copy-run
```

source manifest/commit·실제 size 인자·exe/recording/process receipt SHA-256을 보존한다. 누락된 binary나
다른 정책·누락/추가 phase·잘못된 계수/형식·변경된 frame·미지원0 대체는 거부한다. 실행 중 source/exe
변경도 실패다. SDK·경쟁 framework·전경 창은 사용하지 않는다. 일반 중첩 수명/메모리와 복사 대안의
인과 비교·통제 비용 비교는 다음 실험에서 다룬다.
