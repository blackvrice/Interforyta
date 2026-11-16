# P2-12 모델 transaction 복사 계수 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `d268050`.
세 후보의 네 경로에서 모델 staging copy 지점을 계측하고 같은 시험의 계측 없는 control과 대조했다.
전체 **CTest77개·Python274개**가 통과했다. 별도 counts/control **24 process·168 frame·rollback72회**,
기존 네 경로 scale check12 process·72 frame까지 **새 process36개·240 frame**을 보존했다.
[규약·명령](MODEL_TRANSACTION_COPY_PROTOCOL.md) · [기계 규약](../../fixtures/model-transaction-copy.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/model-copy-audit-01.json)

## 관찰한 복사 경계

Builder State::update, DSL Session::Impl::act, Hybrid View::Owner::mutate의 staging-copy 표현식 바로
앞/뒤를 관찰한다. 정상 완료한 모델 복사만 copies에 더하며 나중에 callback이 실패해도 포함한다.
입력 생성·조회 사본·Frame/문자열/callback·AST evaluation scope 복사와 heap allocation 총계는 세지 않는다.
엔진의 transaction 구현은 각각 유지하고 counter observer와 wire host만 공유한다.

| phase | Builder | DSL AST(shared) | DSL AOT(shared) | Hybrid |
|---|---:|---:|---:|---:|
| initial | 0 | 0 | 0 | 0 |
| 없는 handle | 0 | 0 | 0 | 0 |
| 잘못된 외부 입력 형식 거부 | 0 | 0 | 0 | 1 |
| 없는 domain ID 거부 | 1 | 1 | 1 | 1 |
| 사본 변경 후 명시적 오류 | 1 | 1 | 1 | 1 |
| 정상 마지막 ID 증가 | 1 | 1 | 1 | 1 |
| idle / owner 종료 | 0 | 0 | 0 | 0 |

8/32/128에서 이 패턴이 같았다. **Hybrid는 callback 내부의 입력 검사 전에 모델을 staging하기 때문에
잘못된 형식도1 copy**였다. Builder/DSL은 이 입력을 staging 전에 거부했다. source의 호출 순서와 실제
site 계수가 대응한다. 입력 거부 시점의 차이를 일반 변경 비용/성능 순위로 확대하지 않는다.

정상 변경도 네 경로 모두 전체 목록을 staging한다. DSL의 shared evaluation scope 대안은 render
평가용이며 transaction Environment의 복사를 제거하지 않았다. 현재 fixture에서 그 복사에는22개의
비collection scalar binding도 포함된다. 이 수치는 논리 shape이며 문자열 사본 수나 메모리 바이트가 아니다.

## 모델 payload와 복구

| N | counts 네 경로 합계 copy | 논리 records | 논리 fields | DSL scalar bindings |
|---:|---:|---:|---:|---:|
| 8 | 13 | 104 | 312 | 132 |
| 32 | 13 | 416 | 1,248 | 132 |
| 128 | 13 | 1,664 | 4,992 | 132 |
| 합계 | 39 | 2,184 | 6,552 | 396 |

attempts39/copies39, unclassified0이었다. 완료 copy 이후의 lookup 실패나 부분 변경 후 오류도 계수에
포함된다. 실패한 copy constructor/메모리 할당을 강제로 주입한 결과는 아니다.
각 거부에서 domain model과 prepared frame bytes가 보존됐고, 이후 정상 callback이 성공했다.
초기 Frame은 갱신과 owner 종료 후에도 원래 값을 유지했다. owner 종료 뒤 event는 거부됐으며
teardown의 staging copy는0이었다.
[계수·대조 요약](../../benchmarks/results/authoring-prototypes/2026-11-16/model-copy-counts-01/summary.json) ·
[128개 Hybrid 원시 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/model-copy-counts-01/128-hybrid-counts/recording.json)

## 계측 분리와 회귀

각 size/mode의 counts/control과 네 후보의7개 전체 frame이 모두 같았다. control의 counter는 null이다.
실제 AST frontend1/interpreted7, AOT compiled7, Hybrid native7/style load1도 검사했다.
전용 partial-write hook은 두 probe에만 있고 일반 후보에는 없다. generated Release 빌드 설정에서
전용 실행 파일8종 중 계측 파일4개만 GUI_MODEL_COPY_COUNTS를 정의하고, control4개/일반 scale4개는
정의하지 않는 것을 확인했다. 이12 target의 설정과 project hash를 보존했다.
[빌드 분리 근거](../../benchmarks/results/authoring-prototypes/2026-11-16/model-copy-build-separation-01.json)

두 probe 모두 **timings:null / allocation_bytes:null**이다. 계수 실행을 기존 timing 통계에 섞지 않았다.
추가 native scale check의12 process·72 frame은 기존 구간·출력/실행 통계를 통과했으며 성능 반복군으로
사용하지 않았다. 기존 local state·scope·AOT 생성/진단·style rollback도 전체 회귀에서 통과했다.
[일반 scale 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/model-copy-scale-regression-01/summary.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/model-copy-contracts-01.json) ·
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/model-copy-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/model-copy-build-01.json)

Windows/MSVC19.44·Release·parallel2, SDK/경쟁 framework OFF이며 전경 창을 열지 않았다.
source manifest/commit·명령/size·exe/process/recording/validation SHA-256을 연결했다.
기계 규약/원시 tokens·외부 style·생성 domain header2개도 보존했다. 기존 사용자 로드맵 수정은 유지했다.

## 남은 범위와 다음 작업

계수는 등록된 transaction staging-copy site의 관찰이다. 모든 생성자·할당·수명 전반을 계수하지 않는다.
미지원 shape는 unclassified로 구별하며 이번 fixture에서는0을 확인했다. thread-local process 계수를
phase마다 reset하므로 owner별 누적·재진입·동시성 정보도 제공하지 않는다. 메모리/순수 layout·통제
시간/작성성·일반 중첩 state/lifecycle·최종 Core/G2는 후속이다.

[상세 로드맵](../ROADMAP_STATUS.md#p2-12)에 이번 복사 계수를 **완료**로 표시했다.
다음은 **Hybrid 입력 형식 사전 검사 대안 — 착수대기**다. 같은 성공/거부·rollback·수명 조건에서
잘못된 입력의 staging copy를 줄일 수 있는지 비교한다. 정상 변경의 전체 모델 복사 축소는 별도 후속이다.
