# P2-06/12 Hybrid 동적 목록 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `4c2564f`.
Hybrid에 삽입·삭제·reverse·같은 ID 재삽입·clear의 **공통14단계**를 구현했다.
세 후보의 네 실행 경로에서 새 동적 목록4 process·**56 frame**이 일치했다.
기준17/C1 18단계 회귀까지12 process·196 frame, 기존 style reload 회귀17 frame을 합쳐
**총13 process·213 frame**을 보존했다. 전체 **CTest72개·Python255개**가 통과했다.
[규약·명령](HYBRID_DYNAMIC_LIST_PROTOCOL.md) · [출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-dynamic-audit-01.json)

## 구현과 동일 결과

후보 C의 typed `DynamicModel`·독립 C++ row composition과 기존 transactional View를 사용한다.
행의 geometry는 별도 [dynamic_list.gstyle](../../prototypes/hybrid-cpp-style/dynamic_list.gstyle)에서 읽는다.
다른 후보의 state/layout 엔진은 가져오지 않았다. domain 입력·recording DTO/writer·oracle/실행 검사를 공유한다.

| 시점 | 모든 경로에서 확인한 결과 |
|---|---|
| Projects 증가·Latency 삽입·reverse | 값이 배열 위치가 아닌 ID에 연결되고 순서와 좌표만 바뀜 |
| Latency 증가 | 해당 값24→25, 다른 카드 값 유지 |
| Latency 삭제·이전 handle | 행/버튼 제거, 이전 handle이 모델을 바꾸지 못함 |
| 같은 ID 재삽입 | `Latency restored: 7`, 이전 handle 거부·새 handle로7→8 |
| clear·Projects 재삽입 | 새 값2에서 시작, clear 전 handle 거부·새 handle로2→3 |
| 종료 | 보관한 두 handle이 해제된 owner를 다시 사용하지 못함 |

Builder/DSL AST/DSL AOT/Hybrid의 전체 node/paint·값·순서·geometry가 같았다.
동적 목록 recording별 stale3·identity3·teardown2·잘못된 mutation2·외부 인자 거부1을 검사했다.
네 process 합계는 각각12/12/8/8/4건이다. 미리 정의한 검사 수이며 자연 발생 결함 수가 아니다.
Hybrid는 실제 frame14·style 읽기1회/성공1회/revision1을 확인했다.
DSL 관련 frontend/interpreted/compiled0을 style parser 미실행으로 해석하지 않는다.
Hybrid retained instance 생성/해제 수는 계측하지 않아 null이다.
[Hybrid 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-dynamic-dynamic-hybrid-01/recording.json) ·
[Builder 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-dynamic-dynamic-builder-01/recording.json)

## 추가 native 수명·스타일 검사

- 중간 render 없이 삭제/재삽입·clear/재삽입해도 예전 snapshot handle을 거부했다.
- 중복 ID·음수 값·잘못된 index·없는 대상·알 수 없는 op·외부 payload·overflow는 모델과 prepared frame을 보존했다. 실패 뒤 기존 current handle도 유효했다.
- 빈 초기 목록·잘못된 초기 모델·2047행 상한·owner 이동/이동 원본 접근 거부·종료 handle을 검사했다.
- 필수 dynamic metric이 없는 style·pitch0·범위를 벗어나는 배치는 교체 전에 거부했다. 이전 style/revision/frame/handle을 유지했다.
- 유효 row width600→640은 예전 handle/frame을 무효화하고 새 prepare 뒤 geometry만 바꿨다. 모델 값·과거 Frame은 유지했고 동일 선언/원본 복구도 통과했다.

style preflight는 등록된14단계의 모든 구조적 모양(최대4행·빈 목록·재삽입)을 검사한다.
별도 native 검사 내부의 frame을 공통 recording56 frame에 중복 합산하지 않았다.

## 회귀와 출처

| 과제 | 새 process | frame |
|---|---:|---:|
| 기준17단계 × 네 경로 | 4 | 68 |
| C1 18단계 × 네 경로 | 4 | 72 |
| 동적14단계 × 네 경로 | 4 | 56 |
| 기존 style reload 회귀 | 1 | 17 |

각 과제에서 네 경로의 기록이 같고 기준/C1의 Settings9 frame도 불변이었다.
기존 source mapping·schema/rollback·scope·local state·component 수명 회귀를 포함해 전체 검사를 통과했다.
Windows/MSVC19.44·Release·parallel2, SDK/경쟁 프레임워크 OFF이며 창을 열지 않았다.
고정 source manifest/commit과 실제 exe·명령·stdout/recording/validation hash를 연결했고
외부 style3개와 domain header2개를 보존했다. 기존 사용자 로드맵 수정은 유지했다.
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-dynamic-contracts-01.json) ·
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-dynamic-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-dynamic-build-01.json) ·
[입력 보관](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-dynamic-inputs-01)

## 남은 범위와 현재 작업

작은 목록의 정확성/수명 검사이며 virtualization·일반 local component state·물리 allocation·
OS input/GPU·성능 우열을 측정한 결과가 아니다. 행 한도는 node budget이며 화면에 보이는 행 수가 아니다.
임의 큰 목록/viewport 전체의 style 안전성을 사전 보증하지 않는다.

[로드맵 상세 현황](../ROADMAP_STATUS.md#p2-12)에 동적 목록 하위 작업을 **완료**로 표시했다.
다음은 **Hybrid host local state21단계 — 착수대기**다. Builder/DSL에만 있는 두 scope/key별 상태
pilot을 후보 C로 넓혀 비교한다. 일반 중첩 state/lifecycle와 통제된 작성/진단/비용 비교는 여전히
남아 있어 상위 P2-06/P2-12 및 G2/최종 Core는 완료하지 않았다.
