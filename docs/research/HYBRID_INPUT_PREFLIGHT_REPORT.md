# P2-12 Hybrid 입력 형식 사전 검사 대안 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `1550677`.
잘못된 외부 입력을 모델 staging 전에 검사하는 대안을 기존 callback-time 정책과 비교했다.
전체 **CTest81개·Python282개**가 통과했다. 전후 counts/control12 process·84 frame·rollback36회와
별도 native unit2개를 검증했다. 기존 copy suite24 process·168 frame, 일반 scale check12 process·72 frame까지
**새 fixture process48개·324 frame**을 보존했다. unit의 내부 frame은 이 합계에 더하지 않았다.
[규약·명령](HYBRID_INPUT_PREFLIGHT_PROTOCOL.md) · [기계 규약](../../fixtures/hybrid-input-preflight.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-input-audit-01.json)

## 구현과 입력 거부 순서

연구용 Widget에 선택적인 event variant type metadata와 typed_input helper를 추가했다. 화면에
표시하는 node value/role에서 입력 형식을 추측하지 않는다. prepare는 callback/type metadata를 검증한
후 같은 handler snapshot에 설치한다. callback 없는 metadata·Value 범위 밖 index는 현재 snapshot을
교체하기 전에 거부한다. 선언과 callback 본문이 일치해야 하며 범용 compile-time type system은 아니다.

사전 검사 정책은 owner/prepared/model revision/style revision·handler 존재·enabled를 먼저 확인한다.
그다음 선언한 형식과 실제 Value index가 다르면 같은 invalid_argument를 던지며 callback과 staging을
실행하지 않는다. 오래된/없는/disabled/종료된 event는 기존대로 false가 된다. 형식이 맞는 domain 오류,
semantic 범위 오류와 partial-write 오류는 기존 모델 staging·검사·rollback 안에서 처리한다.
metadata가 없는 callback은 기존 callback-time 검사로 동작한다.

## 실제 계수와 같은 출력

두 정책 모두 같은 metadata-bearing 소스와 등록된7단계를 실행했다. 각 process의 실제 typed input
수는 N이었고, 8/32/128 모두 두 정책×counts/control의 전체 node/paint·값·순서가 같았다.
AST/다른 후보의 구현은 사용하지 않았다. 같은 source commit의 기본 네 경로 copy suite도 재검증했다.

| phase당 완료 staging copy | callback-type | preflight-type |
|---|---:|---:|
| 잘못된 외부 입력 형식 | 1 | 0 |
| 없는 domain ID | 1 | 1 |
| 사본을 변경한 뒤 오류 | 1 | 1 |
| 정상 마지막 ID 증가 | 1 | 1 |
| initial / missing handle / idle / teardown | 0 | 0 |

| counts3개 process 합계 | callback-type | preflight-type |
|---|---:|---:|
| attempts / copies | 12 / 12 | 9 / 9 |
| 논리 records | 672 | 504 |
| 논리 fields | 2,016 | 1,512 |
| scalars / unclassified | 0 / 0 | 0 / 0 |

절감한3 copy는 등록된 잘못된 형식의 입력3건만의 결과다. 정상 변경은 여전히 N개 목록 전체를
staging한다. 이 계수는 모델 복사 표현식/논리 payload를 관찰하며 모든 객체·문자열 생성자나 heap
allocation 횟수/바이트를 세지 않는다. control counter는 null이고 두 probe 모두 timings:null /
allocation_bytes:null이다. 성능·메모리 절감률이나 일반 아키텍처 순위를 주장하지 않는다.
[전후 원시 요약](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-input-comparison-01/summary.json) ·
[128개 사전 검사 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-input-comparison-01/128-preflight-counts/recording.json)

## 오류 복구·metadata·수명

native unit을 두 정책으로 빌드해 네 Value 형식(monostate/bool/int64/string)의 valid4/cross-type12쌍을
검사했다. 잘못된 형식에서 사전 검사 callback은 호출되지 않았고 기존 정책은 callback에서 거부했다.
표시 node value를 event 선언과 다르게 둔 경우에도 선언된 입력 형식을 따랐다.
semantic 범위 실패는 두 정책 모두 copy1회 후 model/prepared frame을 보존했고 같은 현재 handle의
정상 입력이 성공했다. 잘못된 metadata의 실패 prepare도 기존 snapshot/handle을 유지했다.

unprepared/missing/disabled/stale model/stale style/expired owner의 잘못된 입력은 형식 오류보다 먼저
false가 됐다. owner move, 실패 style reload 뒤 현재 입력 유지, 성공 reload 뒤 stale 거부,
metadata 없는 callback의 기존 copy1회 거부도 통과했다.
[기존 정책 unit](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-input-unit-callback-01.json) ·
[사전 검사 unit](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-input-unit-preflight-01.json)

## 기본 실행 분리와 회귀

새 metadata 필드/저장/검증·helper는 GUI_HYBRID_INPUT_STUDY에서만, 사전 검사는 별도
GUI_HYBRID_PREFLIGHT_INPUT에서만 컴파일한다. 두 정의 모두 연구 target의 PRIVATE 설정이다.
일반 Hybrid·기존 copy·scale·local-state·C1 target의 generated Release 정의에는 이 두 flag가 없다.
12 target의 실제 정의/project hash를 보존했다. 기본 정책 승격이나 제품 API 채택은 하지 않았다.
[빌드 분리](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-input-build-separation-01.json)

기본 네 경로 copy suite는 기존39 copy·rollback72회·168 frame을 유지했다. 일반 scale check의
72 frame과 구간 통계도 통과했으며 성능 반복군으로 사용하지 않았다. 기존 기준/C1·local state·
AOT/scope·style rollback 회귀도 통과했다. source manifest/commit·실제 명령/size·exe/recording/
validation/process receipt SHA-256과 archive 입력을 연결했다. Windows/MSVC19.44·Release·parallel2,
SDK/경쟁 framework OFF이며 전경 창을 사용하지 않았다.
[기본 copy 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-input-copy-regression-01/summary.json) ·
[일반 scale 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-input-scale-regression-01/summary.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-input-contracts-01.json) ·
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-input-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-input-build-01.json)

## 남은 작업

현재는 명시적 metadata의 bounded 대안이며 type 선언 오류를 compiler가 추론/보정하지 않는다.
metadata 저장/검색·callback 검사 중복의 시간/메모리 비용도 미계측이다. 과거 binary timing과 이
metadata-bearing 비교군을 직접 합치지 않는다. 일반 state 수명·메모리/순수 layout·통제 비교도 후속이다.

[상세 로드맵](../ROADMAP_STATUS.md#p2-12)에 이번 대안을 **완료**로 표시했다. 다음은
**정상 모델 복사 축소 대안 규약·pilot — 착수대기**다. 단일 항목 변경의 staging 단위/공유 대안을
먼저 고정하고 같은 출력·partial-write rollback·owner/Frame 수명과 실제 지원/미지원 계수를 비교한다.
P2-12/G2와 제품용 Core는 계속 미완료다.
