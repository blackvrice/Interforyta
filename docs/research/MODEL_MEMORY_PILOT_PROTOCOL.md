# P2-12 초기·보존 모델 메모리 반복 pilot 규약

등록일: **2026-11-17 · Asia/Seoul**. [기계 규약](../../fixtures/model-memory-pilot.json) ·
[상위 요청 바이트 규약](HYBRID_ROW_MEMORY_PROTOCOL.md) · [모델 연결 gate](MODEL_MEMORY_GATE_PROTOCOL.md).
이 단계는 gate와 구분한 **72조건×새 process3회=216개**의 observed-only 반복 수집이다.
기존 C++ host·Model/History·교체 allocator·operation을 변경하지 않는다.

## 선행 검증과 실행 순서

size8/32/128×value/structure×보존0/1/4×short-ascii/long-utf8×whole/shared를 사용한다.
첫/셋째 회차는 상위 규약 순서, 둘째는 전체 조건 역순이다. 회차 안에서 같은 조건의 정책 쌍도 뒤집혀
같은 방향으로만 반복하지 않는다. 각 process는 새 owner/input/History의1 cycle이며 시간 warmup을 넣지 않는다.
계획216개 중 하나라도 누락/중복/재정렬·다른 exe/소스로 실행되면 전체 수집을 완료로 판정하지 않는다.

[수집기](../../tools/model_memory_pilot.py)는 `--gate`를 필수로 받는다. 먼저 같은 source manifest/commit과
실제 exe/명령/hash의 gate144process 자료·current/history Frame·최종 수지를 다시 검증한다. 그 뒤 관측 두
실행 파일만 새 process216회 실행한다. gate의 관측72개를 pilot의 첫 회차로 재사용하지 않는다.
full CTest에 이미 실행된 gate는 원본 bytes 그대로 보관해 연결할 수 있으며 보관 때문에 재실행하지 않는다.

native 출력은 기존 p2-model-memory-gate-v1 형식을 그대로 사용하고 gate protocol SHA를 유지한다.
pilot 규약은 그 형식과 상위 메모리/관측자 규약의 SHA-256을 연결한다. 각 process receipt의 workload와
전체 summary는 새 pilot case ID를 사용한다. prototype/API를 변경하거나 기본 정책으로 승격하는 작업이 아니다.

## 실제 범위와 확인 값

지표는 **intercepted C++ requested bytes**다. isolated input/Model/validate의 임시 set·transaction staging/
History reserve/capture/eviction·owner/history 최종 해제를 포함한다. 입력에서 이동한 문자열도 원래 allocation ID로
추적한다. FIFO limit+1의 순간 보존과 임시 요청의 peak도 포함한다.

stack inline 공간·관측자/출력·View owner/Styles/Frame/handler·직접 malloc/OS/CRT metadata/rounding·GPU는
이 값이 아니다. 교체 new/delete의 malloc/aligned-malloc backing 영향이 있으며 제품 heap footprint/RSS와 다르다.
observed에는 추가 Model/Frame/root 사본·weak row observer·별도 재생이 없다. 전체 current/보존 데이터를
const 참조에서 구간 밖으로 직렬화해 각 process의 독립 oracle과 대조한다. mode별 control Frame은 선행 gate에 있다.

모든 process의 실제 input/owner/validation·history 요청/free 도달과 final blocks/bytes0, allocated=freed,
fault/drop/실패/reentry/thread/out-of-scope0을 요구한다. 원시 allocate/free ID stream을 독립 replay해
session/operation 누계·live·peak를 재계산하고 native 총계와 비교한다.
observe operation의 이벤트는 없어야 하고 limit0에는 capture/evict operation 자체가 없어야 한다.

## 집계·반복 일치의 의미

`process-metrics.csv`는 round와 다섯 조건 축·operation·metric·정수 값을 보존한다.
session은 allocated/freed/live/peak 요청 bytes·allocation/free 수·live/max block 수다.
각 operation은 entry live·allocated/freed·allocation/free 수·end live blocks/bytes·phase peak를 보존한다.
개수와 bytes는 metric 이름으로 구분하며 합쳐서 메모리 크기로 바꾸지 않는다.

`condition-statistics.csv`는 각 조건/operation/metric마다 독립 process3개의 round_values/min/median/max/
range(max−min)/identical을 보존한다. 중앙값은 정수3개 중 가운데 값이며 평균/부동소수점으로 바꾸지 않는다.
다른 size/history/title/시나리오를 하나의 sample 집단으로 섞거나216개를 한 조건의 표본 수로 세지 않는다.

| 반복 판정 | 의미 |
|---|---|
| statistics_identical | 같은 조건의 session·모든 operation 정수 값이 세 회차 모두 같음 |
| event_stream_identical | operation별 원시 event 순서/ID/kind/bytes/alignment/hint의 canonical SHA가 같음 |
| profile_bytes_identical | native stdout 전체 bytes SHA가 같음. 데이터/observer metadata도 포함 |

수치가 같아도 이벤트/metadata가 다를 수 있어 세 판정을 따로 남긴다. 유효 실행에서 차이가 생겨도
수집 자체를 실패로 바꾸거나 차이를 숨기지 않는다. raw stream·round_values·범위를 보존하고 원인/한계를
판정한다. 반대로3회 일치도 다른 allocator/ABI·부하·입력에서의 일반적 재현성을 보장하지 않는다.

## 출처·검증과 완료 기준

선행 gate summary hash/source commit을 저장하고 매 process의 source/fixture·정확한 args/모드·실제 exe·
receipt/profile/event SHA-256을 연결한다. compact profile은 native stdout bytes 그대로 보존한다.
별도 verify_results는 gate 선행 조건과 모든 native 기록을 검증하고 통계·두 CSV를 원시 자료에서 다시 계산한다.
같은 policy의 binary는 전 회차/조건에서 같아야 한다. 누락/중복/재정렬·bool/음수/overflow·잘못된 baseline/
phase peak/최종 수지·가짜 통계/CSV·잘못된 gate·기존 파일 덮어쓰기를 거부한다.

완료 기준은216개의 유효 observed process, 조건별3회의 보존된 수지/차이, source/exe/명령·선행 gate,
기존 observer/control/시간 target의 링크 분리와 전체 회귀가 연결되는 것이다. 반복의 동일 여부는 결과이며
성공 조건으로 미리 강제하지 않는다. process_memory_bytes/timing_ms는 null, ranking/architecture 선택은 false다.
이 실행의 process wall time이나 이전 counter-free 시간 pilot을 메모리 절감률과 혼용하지 않는다.

```powershell
python tests/test_model_memory_pilot.py
python tools/model_memory_pilot.py --build out/authoring-contract --gate out/model-memory-connection --output out/model-memory-pilot
```

전제는 현재 source/exe의 성공한 gate 자료다. 출력은 덮어쓰지 않는다. Windows/MSVC·Release·SDK/경쟁
framework OFF·전경 창 없이 순차 실행한다. pilot 중 다른 assistant build/test/benchmark를 동시에 실행하지 않는다.
사용자의 다른 PC 작업·CPU affinity/cache/OS heap 상태는 통제하지 않으며 시간 성능 결론을 내리지 않는다.

후속은 **일반 중첩 state/lifecycle 공통 규약 — 착수대기**다. 고정 host의 제한 과제를 넘어 중첩 path/key·
조건부 숨김/해제·remount/소유자 수명을 후보들에 대응시키는 규약을 먼저 정한다. 순수 layout·State/Layout/Rendering·
통제 작성/진단 비교도 남아 이번 pilot만으로 P2-12/G2/제품 기본 정책을 완료하지 않는다.
