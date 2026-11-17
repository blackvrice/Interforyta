# P2-12 공유 행 모델 구조 변경 결과

실행일: **2026-11-17 · Asia/Seoul**. 구현 소스: `960511e`.
whole/shared 연구 모델에 삽입·삭제·재정렬·같은 ID 재삽입·clear를 추가하고21단계로 대조했다.
전체 **CTest89개·Python298개**가 통과했다. 새 counts/control12 process·trace252 frame·rollback48회·
stale 거부48회와 별도 native unit2개를 확인했다. 현재 handle을 가진 별도 owner의 teardown probe12 frame은
trace에 합산하지 않았다. 값 변경96/입력 사전 검사84 frame까지 **새 fixture process36개·trace432 frame**을 보존했다.
[규약·명령](HYBRID_ROW_STRUCTURE_PROTOCOL.md) · [기계 규약](../../fixtures/hybrid-row-structure.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-structure-audit-01.json)

## 구현과 게시 경계

[두 연구 모델](../../prototypes/hybrid-cpp-style/row_staging.hpp)에 structural 연산을 추가했다.
whole은 vector<Row> 사본에서 구조를 바꾸고, shared는 새 빈 포인터 Table에 필요한 기존 행만 복사해
채운다. 삽입 행은 fresh Row로 만든다. 기존 const Table/Row를 수정하지 않으며, staged Model의 전체
검증이 끝나야 View가 nothrow move로 게시한다. 값 변경은 기존 Table clone+대상 Row 복사를 유지한다.

중복/UTF-8/음수/위치·ID·2,047개 예산을 검사하고, 실패는 active model/prepared frame을 유지한다.
partial insert는 새 Table과 Row를 구성한 뒤 명시적으로 실패해 게시하지 않는다. 같은 현재 handle의
후속 정상 입력도 성공했다. 빈 목록의 reverse/clear와 render 없는 erase→insert도 처리했다.
일반 DynamicList/기본 정책은 교체하지 않았다.

## 같은 모델·화면과 불변 history

8/32/128의 두 정책×counts/control에서21개 전체 cards·node/paint·값·순서가 같았다.
added 삽입→역순→증가→삭제→같은 ID 재삽입→새 값 증가→clear→item-0 재삽입·증가를 확인했다.
삭제/재삽입·clear 뒤에도 과거 이벤트는4번 모두 거부됐고, 중복·없는 삭제·위치·부분 삽입 오류4종은
원본을 보존했다. 마지막 empty idle은 root/title만 남고 typed input은0이었다.

shared는 각 단계의 root 게시/rollback·유지 행 identity를 검사했다. reverse/erase는 기존 행 객체를
공유하고, 같은 ID 재삽입과 clear 후 새 행은 과거 행과 다른 객체였다. 단계별21개 root를 보존해
후속 갱신과 owner 종료 뒤에도 내용/순서가 그대로인지 확인했다. whole의 해당 metadata는 미지원 null이다.
[전후 요약](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-structure-comparison-01/summary.json) ·
[128개 shared 원시 기록](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-structure-comparison-01/128-shared-counts/recording.json)

## 생성·복사·참조 계수

기존 값 변경 v1의6개 필드를 유지하고 구조 연구에만 fresh Row 생성·구조 Table build·유지 포인터
복사를 추가했다. Model/Row copy는 생성자 완료, fresh Row는 Card 입력 생성자 완료이며 move/copy
생성자를 fresh로 합치지 않는다. 구조 Table은 필요한 크기로 reserve한 뒤 기존 행 참조만 채운다.
새 행 포인터의 이동과 모든 shared_ptr/allocator 연산 총계는 이 계수가 아니다.

| counts3개 process의 혼합21단계 합계 | whole-model | shared-rows |
|---|---:|---:|
| Model copy | 45 | 45 |
| root 참조 복사 | 0 | 45 |
| Row copy / 논리 fields | 1,884 / 5,652 | 9 / 27 |
| fresh Row 생성 | 180 | 180 |
| 값 변경 Table clone / pointer slot 복사 | 0 / 0 | 9 / 345 |
| 구조 Table build / 유지 포인터 복사 | 0 / 0 | 27 / 849 |

shared의 Row copy9회는 값 증가3단계×3 sizes의 결과다. 구조 연산은 기존 Row를 복사하지 않았다.
포인터 목록은 새로 만들며849개 기존 행 참조를 구조 목록에 복사했고, 별도 값 변경 clone에서345개
slot을 복사했다. 실패한 partial insert의 fresh Row도 계수했다. fresh180개는 초기168+삽입/재삽입9+
게시하지 않은 삽입3개다. 전체 Row 객체/문자열·할당·메모리 총량으로 해석하지 않는다.

control counter와 timing/allocation_bytes는 null이다. history 보존과 teardown probe는 정확성용이며
생산 성능 반복군이 아니다. 구조 변경도 전체 검증/렌더와 포인터 목록 비용이 남으며, 초기 공유 객체/
참조 카운트·과거 root 보존·메모리/시간의 이득을 이 계수로 확정하지 않는다.

## 수명·실패와 이전 규약 회귀

native unit 두 정책에서 insert/erase/reverse/clear 뒤 오류·잘못된 UTF-8/음수/중복/위치/한계 거부,
현재 handle 보존과 renderless 재삽입, owner move/종료·과거 Frame을 검증했다. shared root와 행은
const ownership이고, 새로 만든 미게시 Row가 오류 후 해제됨을 weak_ptr로 확인했다. 삭제된 행도
명시적으로 잡은 마지막 과거 root를 놓으면 해제됐다. root가 남아 있으면 의도대로 읽을 수 있었다.
[whole unit](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-structure-unit-whole-01.json) ·
[shared unit](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-structure-unit-shared-01.json)

새 구조 flag/추가 필드는 PRIVATE 연구 target에서만 컴파일된다. 기존 값 변경 v1은6개 계수·
96 frame·행672/9를 유지했고, 입력 사전 검사도84 frame·typed copy1→0을 유지했다.
12개 generated Release 정의/project hash를 대조했다. 기존 기준/C1·동적 목록·local state·AOT/scope·
style 회귀도 통과했다. source commit/manifest·실제 명령/size·exe/process/recording/validation hash와
원시 입력을 연결했다. Windows/MSVC19.44·Release·parallel2, SDK/경쟁 framework OFF, 전경 창은 사용하지 않았다.
[빌드 분리](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-structure-build-separation-01.json) ·
[값 변경 v1 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-structure-value-regression-01/summary.json) ·
[입력 사전 검사 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-structure-input-regression-01/summary.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-structure-contracts-01.json) ·
[구성](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-structure-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-structure-build-01.json)

## 남은 작업

[상세 로드맵](../ROADMAP_STATUS.md#p2-12)에 구조 변경 pilot을 **완료**로 표시했다.
다음은 **전체/공유 모델 비계측 비용 비교 규약·pilot — 착수대기**다. counter/history probe를 배제한
동일 출력·구간·반복/순서를 고정하고 초기 구성·값/구조 갱신·frame 산출·종료 비용을 분리한다.
현재는 bounded 모델 대안이며 일반 mutable vector callback·중첩 state/effect/async·메모리/순수 layout·
통제 작성성/진단과 State/Layout/Rendering 대안도 후속이다. P2-12/G2·기본 정책/제품 Core는 계속 미완료다.
