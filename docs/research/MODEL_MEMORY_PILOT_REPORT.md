# P2-12 초기·보존 모델 메모리 반복 pilot 결과

실행일: **2026-11-17 · Asia/Seoul**. 소스 기준: `199eef0`.
**72개 조건×새 process3회=216개의 반복 메모리 pilot을 완료**했다. 전체 **CTest101개·Python368개**가 통과했다.
모든216개 실행이 실제 current/history 데이터 oracle과 일치했고 마지막 target live blocks/bytes가0으로 돌아왔다.
**72/72조건에서 세 회차의 전체 수치·canonical 이벤트 stream·captured profile bytes가 각각 모두 일치**했다.
이것은 등록 조건과 현재 MSVC/allocator 경로에서의3회 재현 결과이며 일반 UI/heap footprint/속도 순위가 아니다.
[규약·명령](MODEL_MEMORY_PILOT_PROTOCOL.md) · [기계 규약](../../fixtures/model-memory-pilot.json) ·
[216개 기록·모든 통계](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-pilot-native-01/summary.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-pilot-audit-01.json)

## 실제 실행과 선행 gate

기존 observed whole/shared 실행 파일과72조건(size8/32/128·value/structure·history0/1/4·short-ascii/long-utf8)을
그대로 썼다. 각 조건마다 독립 process3회이며 둘째 회차는 전체 조건/정책 쌍 순서를 뒤집었다.
C++ host·Model/History·관측자·기본 정책은 변경하지 않았다. native profile은 기존 gate case ID/format을
유지하고 새 pilot 규약이 그 SHA와 상위 메모리/관측자 규약을 연결했다.

같은 source/exe의 gate를 필수 입력으로 검증한 뒤 pilot을 실행했다. 전체 CTest 안의 gate144process는
current/history Frame witness900개·기존 List reference360개를 대조했고 저수준 관측자3process/66canary도
통과했다. 이 원본을 bytes 그대로 보관했다. 보관 때문에 gate를 재실행하거나 그 observed72개를 pilot에 섞지 않았다.
[선행 gate](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-pilot-gate-01/summary.json) ·
[CTest/보관 연결](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-pilot-archive-01.json) ·
[관측자 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-pilot-observer-regression-01/summary.json)

pilot은 모든 build/test가 끝난 뒤216process를 순차 실행했다. 다른 assistant build/test/benchmark를 동시에
실행하지 않았고 전경 창을 쓰지 않았다. 사용자의 다른 PC 작업·OS heap·affinity/cache는 통제하지 않았다.
process wall time을 성능 sample로 쓰지 않으며 process_memory_bytes/timing_ms는 null이다.

## 재현·수지 결과와 CSV

raw allocation ID별 요청량을 free에 연결해 누계·구간 진입 live·operation/session peak를 다시 계산했다.
관측에는 Model/input/validation/History·입력 문자열 이동·staging/capture/FIFO reserve/eviction·owner/history
해제를 포함했다. 마지막 target0과 allocated=freed, fault/drop/실패/reentry/thread/out-of-scope0을216개 모두 확인했다.
보존0은 owner_release에서 live0이고 보존1/4는 마지막 history_release까지 live가 남는 점도 모든 회차에서 일치했다.

| 반복 판정 | 결과 | 확인한 범위 |
|---|---:|---|
| 전체 정수 통계 동일 |72/72조건|session/모든 operation 요청·해제·live·peak와 블록 수|
| canonical 이벤트 stream 동일 |72/72조건|operation 순서와 allocation/free ID·family·bytes·alignment/hint|
| captured profile bytes 동일 |72/72조건|current/history 데이터와 observer metadata까지 포함|
| 최종0 수지 |216/216process|target live blocks/bytes0, 누계/할당-free 수 일치|

조건/operation/metric별 **11,520개 집계 행**, 독립 회차의 **34,560개 원시 metric 행**을 CSV로 보존했다.
각 집계는3개 process의 round_values/min/median/max/range/identical을 포함한다. 이번 range는 모두0이었다.
수치가 달라지는 경우를 거부하지 않고 그대로 보존하도록 구현했으며12개 새 unit이 그 정상 변동도 검증했다.
216개를 한 조건의 표본 수로 세거나 다른 size/history/title을 하나로 합치지 않았다.
[회차별 metric CSV](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-pilot-native-01/process-metrics.csv) ·
[조건별3회 통계 CSV](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-pilot-native-01/condition-statistics.csv)

profile bytes는 receipt에 저장된 stdout 텍스트를 UTF-8로 보존한 값이다. 별도 verify_results로 선행 gate와
모든 실제 exe/명령/source·원시 profile·event hash, 통계/두 CSV를 다시 계산했다. source/exe 변동·조건 누락/
중복/재정렬·bool/음수/overflow·잘못된 baseline/peak·가짜 통계/CSV·기존 파일 덮어쓰기는 거부한다.

## 관찰한 생성/전체 범위 차이

이번36개 whole/shared 짝에서 shared의 **session 누적 요청량과 peak live requested bytes는36/36 모두 낮았다**.
하지만 **owner_construct 구간의 추가 성공 요청량은36/36 모두 whole이 낮았다**. 같은 데이터를 처리해도
한 구간과 전체 task의 판단이 달라질 수 있어 기본 정책/일반 메모리 우열을 선정하지 않았다.

다음은 value/history0/short-ascii의 모델 생성 구간 추가 요청 bytes다. 이동한 문자열의 원래 요청은 input_build에
있으며 이 구간 요청량만을 전체 초기 보유 메모리/heap footprint로 읽지 않는다.

| row 수 | whole owner_construct 요청 bytes | shared owner_construct 요청 bytes |
|---:|---:|---:|
| 8 | 576 | 872 |
| 32 | 2304 | 3368 |
| 128 | 9255 | 13352 |

다음은 가장 큰 등록 크기128·long-utf8의3회 중앙값이다. 모든 회차가 같았고 각 값의 min=max=median이다.
전체 task는 입력 생성·검증 임시 요청·transaction·FIFO 보존/제거/해제까지 포함한다. 단위는 C++ requested bytes다.

| scenario | history 한도 | 방식 | 누적 성공 요청 bytes | session peak live bytes | owner 종료 뒤 live bytes |
|---|---:|---|---:|---:|---:|
| value | 0 | whole-model | 202315 | 80014 | 0 |
| value | 0 | shared-rows | 172917 | 50616 | 0 |
| value | 1 | whole-model | 274137 | 115957 | 35943 |
| value | 1 | shared-rows | 172965 | 50664 | 40024 |
| value | 4 | whole-model | 274233 | 116053 | 71918 |
| value | 4 | shared-rows | 173037 | 50736 | 42480 |
| structure | 0 | whole-model | 343413 | 86037 | 0 |
| structure | 0 | shared-rows | 196067 | 50712 | 0 |
| structure | 1 | whole-model | 487833 | 121980 | 344 |
| structure | 1 | shared-rows | 196115 | 50760 | 400 |
| structure | 4 | whole-model | 487929 | 216066 | 72478 |
| structure | 4 | shared-rows | 196187 | 54944 | 42888 |

value/history1에서 owner 종료 뒤 live는 whole35,943/shared40,024bytes로 shared가 높았다. history4에서는
whole71,918/shared42,480bytes였다. 보존 수준·버전별 row/control-block 공유와 문자열 수명에 따라 어느
구간에서 마지막 소유권이 끊기는지가 다르며 이 표를 원인별 독립 바이트로 분해하지 않았다.
각 기본 구성/control block·STL 저장소를 관측하면서도 임의 sizeof/포인터 수로 절감률을 추정하지 않았다.

## 한계와 다음 개발

이것은 **intercepted C++ requested bytes**다. stack inline·관측자/출력·View/Styles/Frame/handler·직접 malloc/
OS/CRT metadata·rounding/fragmentation·GPU는 이 지표가 아니다. 교체 allocator backing도 제품의 allocator와
동작/관측 부하가 다를 수 있다.3회 일치는 긴 제목/지정 크기·보존 한도의 재현이며 다른 문자열·변경 빈도·
allocator/ABI·실제 UI나 RSS에서의 일반적 재현을 보장하지 않는다. 기존 시간 pilot은 공유 방식의 일관된
속도 우위를 확인하지 못했으므로 여기의 requested-byte 결과를 시간/제품 정책 결론으로 바꾸지 않는다.

MSVC19.44.35228.0·Windows x64·Release·parallel2, SDK/경쟁 framework OFF로 검증했다.
**116개 C++ project**의 Release 소스/정의/옵션에서 관측자 링크는 기존 canary1+observed2에만
있었고 control2·기존 시간 target에는 없었다.
[링크 분리](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-pilot-isolation-01.json) ·
[구성](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-pilot-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-pilot-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-pilot-contracts-01.json) ·
[pilot 실행](../../benchmarks/results/authoring-prototypes/2026-11-17/model-memory-pilot-pilot-controller-01.json)

검증 준비 중 로컬 Git pack 손상을 발견했다. 원격 복사본의 fsck와 대상1,360개 객체 존재를 확인해 복구했고
로컬 전체 fsck도 통과했다. 원래 pack은 보관했으며 HEAD/index/작업 문서는 보존했다. 복구 후에도 같은 고정
source commit으로 위 검증과 측정을 진행했다.

[상세 로드맵](../ROADMAP_STATUS.md#p2-12)에 이번 메모리 반복 pilot을 **완료**로 표시했다.
다음은 **일반 중첩 state/lifecycle 공통 규약 — 착수대기**다. 고정 host21단계에서 나아가 중첩 path/key·
조건부 숨김/해제·remount/owner 수명의 후보별 공통 과제를 먼저 정한다. 순수 layout·State/Layout/Rendering
대안·통제 작성/진단 비교가 남아 P2-12/G2/제품 기본 정책은 계속 미완료다.
