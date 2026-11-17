# P2-12 정상 값 변경의 행 staging 복사 축소 결과

실행일: **2026-11-17 · Asia/Seoul**. 구현 소스: `d365095`.
Hybrid의 같은 View·외부 style·입력 사전 검사에서 전체 복사와 불변 행 공유의 두 모델을 대조했다.
전체 **CTest85개·Python290개**가 통과했다. 새 counts/control12 process·96 frame·rollback36회와
별도 native unit2개를 검증했다. 기존 입력 사전 검사12 process·84 frame·기본 copy24 process·168 frame까지
**새 fixture process48개·348 frame**을 보존했다. unit의 내부 frame은 이 합계에 중복 합산하지 않았다.
[규약·명령](HYBRID_ROW_STAGING_PROTOCOL.md) · [기계 규약](../../fixtures/hybrid-row-staging.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-row-audit-01.json)

## 구현과 소유권

[연구용 row_staging.hpp](../../prototypes/hybrid-cpp-style/row_staging.hpp)에 두 모델을 추가했다.
whole-model은 vector<Row>를 staging해 N개 행 데이터를 복사한다. shared-rows는 불변 Table의 root를
공유하고, 값 변경 때 N개 행 포인터 목록과 대상 Row1개를 복사한다. Table/Row는 모두 const ownership으로
게시하며 mutable alias를 내보내지 않는다. 조회는 const Card를 반환하고 외부 cards 조회 결과는 값 사본이다.

두 모델 모두 기존 View가 Model next→edit→전체 validate→nothrow move 게시를 수행한다.
사본의 값을 변경한 뒤 실패하더라도 active root/Frame은 그대로다. 성공 갱신도 과거 root/Frame을
바꾸지 않는다. 별도 검사에서 변경하지 않은 행의 identity 공유, 변경 행만의 새 identity와
두 번 연속 갱신 시 과거 root 보존을 확인했다. owner 이동·종료와 handle은 기존 View 경계를 따른다.

이 비교의 baseline도 Row wrapper를 쓰는 새 연구 모델이다. 과거 DynamicList binary의 시간이나
이전 generic payload 계수와 같은 반복군으로 합치지 않는다. 일반 DynamicList/API는 교체하지 않았다.

## 실제 관찰한 복사

두 정책 모두 preflight-type으로 잘못된 입력을 먼저 거부한다. 동일한8단계와8/32/128개 row에서
두 정책×counts/control의 전체 node/paint·값·순서가 같았다. 마지막 ID, 그다음 첫 ID만 증가했고
오류 뒤에도 정상 callback이 성공했다. actual typed input N·native frame8·style 읽기1도 확인했다.

| 단일 정상 변경 | whole-model | shared-rows |
|---|---:|---:|
| Model copy constructor | 1 | 1 |
| root 참조 복사 | 0 | 1 |
| 행 포인터 목록 clone | 0 | 1 |
| 복사한 행 포인터 slot | 0 | N |
| Row copy constructor | N | 1 |
| 논리 Card field 복사 | 3N | 3 |

**줄어든 것은 staging의 행 데이터 복사 N→1이며 Model copy 자체는 두 방식 모두1회다.**
Shared도 포인터 목록 N개를 복사하고 전체 model 검증/Frame 생성을 수행한다. 상수 시간 갱신은 아니다.
없는 domain ID에서는 whole이 N개 행을 staging한 뒤 거부하고 shared는 root 복사 뒤 조회만 하고 거부했다.
사본을 수정한 후 오류가 난 경로는 whole N개/shared1개 행의 복사를 기록한 뒤 원본을 보존했다.

| counts3개 process 합계 | whole-model | shared-rows |
|---|---:|---:|
| Model copy | 12 | 12 |
| root 참조 복사 | 0 | 12 |
| 포인터 목록 clone | 0 | 9 |
| 행 포인터 slot 복사 | 0 | 504 |
| Row copy | 672 | 9 |
| 논리 Card field 복사 | 2,016 | 27 |

각 N의 whole Row copy는4N, shared는3이다. 정상 변경2회 외에 missing ID/partial-write 실패도
모델 staging 계수에 포함된다. 초기 생성·없는 handle·잘못된 입력 형식·idle·teardown은0 copy였다.
[전후 요약](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-row-comparison-01/summary.json) ·
[128개 shared 원시 기록](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-row-comparison-01/128-shared-counts/recording.json)

## 복구·수명·지원 경계

native unit 두 정책에서 부분 변경 뒤 오류, 잘못된 UTF-8 title의 검증 실패, int overflow의 model/
prepared frame 보존과 현재 handle의 후속 정상 입력을 확인했다. 빈 모델·중복 ID·음수/잘못된 UTF-8·
2,048개 한계 거부, 과거 root/Frame 보존과 바뀌지 않은 행 공유도 검사했다.
owner move·moved-from 접근 거부·stale revision/expired event, 실패 style reload 뒤 현재 입력 유지와
성공 reload 뒤 stale 거부·geometry/state 보존도 통과했다.
[whole unit](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-row-unit-whole-01.json) ·
[shared unit](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-row-unit-shared-01.json)

이번은 **값 변경 전용**이다. 삽입/삭제/재정렬·목록 크기 변경과 일반 mutable vector callback은 후속이다.
계수는 완료한 연구용 Model/Row copy constructor와 명시 Table clone을 관찰한다. 입력 생성/조회 사본,
callback/string/Frame 복사·검증용 set·모든 shared_ptr 참조 연산·allocator 총량은 포함하지 않는다.
실패한 allocation/copy constructor를 강제로 주입하지 않았다. control counter는 null이며 timings/
allocation_bytes도 null이다. 초기 shared 행별 객체/참조 카운트 구성과 오래된 root 유지의 시간/메모리
비용은 아직 측정하지 않았다. 행 복사 계수를 성능/메모리 절감률로 바꾸지 않는다.

## 회귀·출처와 다음 작업

별도 PRIVATE study target에서만 두 모델과 계수를 컴파일한다. 일반 Hybrid·scale·local-state·C1와
기존 copy/입력 사전 검사 target의 row-study flag가 없는 것을 generated Release 정의12개와 project
hash로 확인했다. 기존 입력 사전 검사의 typed copy1→0, 기본 네 경로 copy39회·rollback72회도 유지했다.
전체 기준·동적 목록·상태/scope·AOT·style 회귀가 통과했다. Windows/MSVC19.44·Release·parallel2이며
SDK/경쟁 framework OFF, 전경 창은 사용하지 않았다. source commit/manifest·실제 size 명령·exe/
recording/validation/process SHA-256과 원시 입력을 연결했다.
[빌드 분리](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-row-build-separation-01.json) ·
[입력 사전 검사 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-row-input-regression-01/summary.json) ·
[기본 copy 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-row-copy-regression-01/summary.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-row-contracts-01.json) ·
[구성](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-row-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-row-build-01.json)

[상세 로드맵](../ROADMAP_STATUS.md#p2-12)에 이번 정상 값 변경 pilot을 **완료**로 표시했다.
다음은 **공유 행 모델의 구조 변경 pilot — 착수대기**다. 삽입/삭제/재정렬·같은 ID 재삽입·clear의
root/행 identity와 rollback·수명·복사/생성 계수를 고정한다. 통제 비용·메모리/순수 layout·일반 수명과
State/Layout/Rendering 대안이 남아 P2-12/G2·기본 정책·제품 Core는 계속 미완료다.
