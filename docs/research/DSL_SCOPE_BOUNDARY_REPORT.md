# P2-06/12 공유 scope 경계 검증·기본 정책 승격

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `e263d49`.
중첩 반복·두 collection·빈 목록과 오류/복구를 대조한 뒤 **연구용 CMake DSL target의 기본을 shared로
전환했다**. `GUI_DSL_USE_SHARED_SCOPES=OFF`로 copy를 선택하는 별도 새 빌드도 검증했다.
전체 **CTest 48개·Python 205개**, 별도 보관 실행14개·**성공 frame194개**가 통과했다.
[규약·재현 명령](DSL_SCOPE_BOUNDARY_PROTOCOL.md) · [출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/promotion-audit-01.json)

## 확대 검증한 경계

groups의 반복이 Group component 안의 items 반복을 호출하고 다시 Cell component를 실행한다.
두 index는 서로 다른 lexical scope에 속한다. group/item ID·title·값을 명시적으로 전달해 각 행의
ID·위치·text·paint가 맞는지 확인했다. item button은 item ID를 소유하므로 하나를 갱신하면
그 item을 표시하는 두 group의 값이 함께 바뀐다. 양쪽 collection의 순서 반전에도 연결이 유지됐다.

| 상황 | 검증 결과 |
|---|---|
| items/groups 비우기 | 해당 조합의 cell과 button이 사라지고 root만 남음 |
| 새 항목/그룹 채우기 | 새 ID·title·값·좌표가 반영되고 예전 handle은 거부 |
| action이 복사본의 값99를 쓴 뒤 예외 | live model·마지막 정상 snapshot 유지, 기존 유효 handle 정상 전달 |
| action commit 뒤 overflow/중복 ID/width0 | 평가 실패, stale snapshot 읽기·이전 handle 거부, 보관한 과거 Frame 유지 |
| 각 오류 복구 | 같은 model에서 정상 frame 산출과 새 handle 사용 가능 |
| owner 종료 | 만료 handle 거부, caller 소유 Frame 내용 유지 |

AST/AOT×명시적 copy/shared/default의 **6개 새 process**에서 성공72 frame·102 step·기대 렌더
오류18개를 검증했다. 오류 process를 실행 실패로 숨기지 않고 각 recording의 error step에 보존했다.
세 오류는 사전에 정의한 부정 검사이며 정상 프로그램에서 자연 발생한 오류 수가 아니다.
overflow/중복 ID의 원문 정의 위치와 Group→Cell 호출 위치가 일치했다. viewport 입력 guard의
진단은 등록한 원문1:1 위치였다. Python oracle은 원문의 고유 anchor로 위치를 계산하고 전체 frame과
진단·rollback·수명 검사 결과를 대조한다.
[확대 과제 결과](../../benchmarks/results/authoring-prototypes/2026-11-16/promotion-boundary-01/summary.json) ·
[기본 AST 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/promotion-boundary-01/ast-default/recording.json) ·
[기본 AOT 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/promotion-boundary-01/aot-default/recording.json)

## 기본 선택과 되돌림

CMake 옵션 `GUI_DSL_USE_SHARED_SCOPES`의 기본값은 ON이다. DSL interface target이
`GUI_DSL_DEFAULT_SHARED_SCOPES`를 전파한다. 명시적 copy/shared 비교 target은 각각 정책을
고정해 기본값 변화에 영향을 받지 않는다. 두 명시적 정책 macro를 동시에 지정하면 compile-time 거부다.
CMake target 없이 header만 사용하는 경우의 fallback은 copy다. 안정된 public Core API는 아직 아니다.

기본 AST/AOT host로 기준17·C1 18·동적14단계를 **6개 새 process·98 frame**에서 다시 검증했다.
일반 host의 생성 프로젝트 파일에서 명시적 정책 override 없이 default shared 정의를 상속함도 확인했다.
별도 `out/scope-copy-fallback-20261116-01`은 OFF로 새로 구성하고 default AST/AOT만 빌드했다.
그 두 실행이 실제 copy 정책을 보고하며 확대 과제24 frame·기대 렌더 오류6개를 통과했다.
OFF 구성에서 전체 CTest를 반복한 것은 아니며 default AST/AOT의 확대 과제를 검증한 범위다.
[되돌림 결과](../../benchmarks/results/authoring-prototypes/2026-11-16/promotion-fallback-01/summary.json) ·
[OFF 구성](../../benchmarks/results/authoring-prototypes/2026-11-16/promotion-fallback-configure-01.json) ·
[OFF 빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/promotion-fallback-build-01.json)

[이전 비교](DSL_SCOPE_REPORT.md)의 성능·계수 근거와 이번 수명/복구 결과를 바탕으로 공유 정책을
연구 DSL의 기본 최적화로 적용했다. model transaction·snapshot/event 인자의 소유권은 유지한다.
이번 작업에서 성능을 새로 재측정하지 않았으므로 이전 숫자를 현재 기본 빌드의 새 측정값으로 쓰지 않는다.
scope 비교 규약은 v2로 올려 기본 shared와 명시적 copy 대조를 구별한다. 과거 v1 결과는 원래 소스
`ff9d3e3`과 함께 보존했다. 작성 문법·Retained/Immediate·최종 아키텍처의 선택과는 별개다.

## 회귀·출처·남은 범위

기존 native source mapping, parser/type·범위·중복 ID·component 인자·callback 재진입·이동·
snapshot 소유권, Builder 및 모든 기존 headless recording이 함께 통과했다.
Windows/MSVC19.44, Release/parallel2, SDK/경쟁 프레임워크 OFF다. 창을 열지 않았다.
고정한 소스에서 configure/build/CTest, 실제 exe·fixture·원문·recording·validation hash와
실행 경로 카운터를 연결했다. 실행 중 source manifest는 유지됐으며 기존 사용자 로드맵 수정은 보존했다.
[ON 구성](../../benchmarks/results/authoring-prototypes/2026-11-16/promotion-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/promotion-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/promotion-contracts-01.json) ·
[검증 DSL 원문](../../benchmarks/results/authoring-prototypes/2026-11-16/promotion-generated-01/scope_boundary.gui) ·
[생성 C++/진단 map](../../benchmarks/results/authoring-prototypes/2026-11-16/promotion-generated-01/generated_renderers.hpp.map.json)

**처음부터 빈 collection은 여전히 거부**한다. 현재 API가 초기 record에서 schema를 추론하기 때문이다.
초기 유효 schema 뒤에 비워졌다가 다시 채워지는 목록은 이번 과제에서 통과했다. 다음은 명시적 collection
schema를 받아 초기 빈 목록을 지원하는 것이다. sanitizer·allocation failure·동시성/비동기 수명·local
component state·OS input/IME/접근성·픽셀/GPU·통제 생산성, G2와 최종 Core/문법 선정은 후속이다.
