# P2-01 공통 계약 구현·검증 결과

실행일: **2026-11-11 · Asia/Seoul**. 소스: `84a41f3`.
**Settings와 Dashboard 부분 과제의 P2-01 계약 구현·검증 완료**.
독립 후보 A/B/C와 제품용 UI Core는 아직 구현하지 않았다.
이는 P2-01 등록 당시 상태다. 후속 [P2-02 Builder 결과](CPP_BUILDER_REPORT.md)에서 첫 독립 후보의
실제 17단계 실행을 검증했다. 아래 P2-01 계획/reference 기록은 당시 자료 그대로 보존한다.
[G1 검토](PHASE1_REPORT.md) · [등록 규약](AUTHORING_PROTOTYPES_PROTOCOL.md)

## 구현

`fixtures/authoring-prototypes.json`과 `tools/authoring_prototypes.py`에 초기 상태·이벤트·기대 관찰을
정의했다. 기존 Settings/Dashboard/tokens에서 domain 값을 읽는다. Settings 9단계와 Dashboard
부분 과제 8단계, 합계 17개 프레임에 논리 노드와 painter 순서의 사각형/텍스트 기록을 검사한다.

Settings의 잘못된 Save·한국어 값·조건부 오류·테마, Dashboard의 카드 값 갱신·stable ID 재정렬·
반응형 배치·오류 복구를 포함한다. Dashboard 목록·chart, 실제 OS 입력·픽셀은 범위 밖이다.
`prototypes/common/recording.hpp`는 C++23 DTO와 JSON writer다. UI tree·state propagation·layout
계산을 제공하지 않으며 각 후보가 자신의 엔진으로 생성한 결과를 기록해야 한다.

계획과 reference 예제는 후보 실행과 구분해 보관했다. 세 후보는 모두 `not_run`이고,
reference는 `contract-reference`, `candidate=null`이다. validator는 이를 후보 결과로 거부한다.
입력 자료의 구조 검사에 통과해도 실제 후보 실행·GPU 검증·아키텍처 선정으로 보고하지 않는다.

## 실제 검증

외부 프레임워크 네 개와 SDK probe를 모두 OFF로 구성한 Windows/MSVC 19.44/Release 빌드다.
네이티브 UI 창과 전경 조작 없이 검사했다.

| 항목 | 결과 | 실행 기록 |
|---|---|---|
| CMake 구성·빌드 | 통과 | [configure](../../benchmarks/results/authoring-prototypes/2026-11-11/configure-01.json), [build](../../benchmarks/results/authoring-prototypes/2026-11-11/build-01.json) |
| 전체 headless CTest | **12/12 통과** | [전체 로그 포함 receipt](../../benchmarks/results/authoring-prototypes/2026-11-11/contracts-01.json) |
| Python 검사 | **141개 통과**, 새 P2 검사 13개 포함 | 위 CTest의 실제 unittest 출력. C++ 기록기 연동 검사도 실행, skip 없음 |
| 계획 생성 | 후보 3개 `not_run`, 후보당 관찰 17개 계획 | [계획](../../benchmarks/results/authoring-prototypes/2026-11-11/plan-01.json), [생성 기록](../../benchmarks/results/authoring-prototypes/2026-11-11/plan-controller-01.json) |
| reference 생성 | 관찰 17개. 후보 실행 자료 아님 | [예제](../../benchmarks/results/authoring-prototypes/2026-11-11/reference-01.json), [생성 기록](../../benchmarks/results/authoring-prototypes/2026-11-11/reference-controller-01.json) |
| 자료·소스 해시 감사 | 통과 | [감사 결과](../../benchmarks/results/authoring-prototypes/2026-11-11/validation-01.json) |

C++ 검사와 Python JSON parser를 연결해 UTF-8 한글, 따옴표·역슬래시·제어문자, null/bool/int/string,
64-bit 정수, painter 순서를 대조했다. stream의 locale·hex/boolalpha 설정을 바꿔도 JSON 숫자와
타입을 보존했다. 잘못된 UTF-8, 출력 오류, 누락된 후보 ID도 거부했다.
이 C++ 실행 파일은 직렬화 검사 벡터를 출력하며, 전체 후보 acceptance를 통과하는 UI 구현이 아니다.

프로토콜 타입 변경, frame 누락·중복·순서 변경, stale 값·stable ID 중복·숨겨야 할 노드의 잔존,
그리기 순서·좌표·문자열·색 변경, bool/int/float/null 치환, fixture/후보 해시·ID 불일치를 거부했다.
기존 결과 파일 보호와 실패한 validation의 결과 미생성도 확인했다.
초기 부정 검사에서 paint bounds 변경이 노드 bounds에도 전파되는 oracle 내부 alias를 발견해
두 기록의 좌표 배열을 분리했고, 최종 고정 소스의 전체 회귀가 통과했다.

## 다음 구현

P2-02의 C++ Builder에서 component/state/lifecycle/layout을 독립 구현하고 이 17단계 결과와
대조한다. 이후 P2-03 DSL은 자체 parser·진단·상태·layout 경로로 같은 과제를 실행한다.
두 후보의 수명·구독 해제·이동/복사·재사용·실패 진단 검사와 실제 실행 기록은 그 구현에 연결한다.
공통 계약만으로 G2·최종 작성 방식·GPU renderer를 완료한 것으로 판정하지 않는다.
