# P2-02 독립 C++ Builder 후보 결과

실행일: **2026-11-11 · Asia/Seoul**. 소스: `47d447f`.
**Settings/Dashboard 부분 과제의 headless Builder 후보 구현·검증 완료**.
후보 한 개의 결과이며 G2·작성 문법·최종 내부 아키텍처는 아직 선정하지 않았다.
[공통 계약](AUTHORING_PROTOTYPES_PROTOCOL.md) · [후보 소스와 사용법](../../prototypes/cpp-builder/README.md)
후속 [DSL 후보와 같은 소스의 재실행 대조](DECLARATIVE_DSL_REPORT.md)에서 두 독립 후보의 출력을 확인했다.
아래는 첫 Builder 구현 당시의 기록과 한계다.

## 구현한 후보

`prototypes/cpp-builder/engine.hpp`에 자체 `State<T>`, RAII 구독, fluent `Element`, 조건부 생성과
반복 component, fill/fixed/stretch/grid 배치, stable ID reconciliation과 그리기 순회를 구현했다.
`app.hpp`의 Settings/Dashboard 모델과 control/metric component가 이 엔진으로 화면을 구성한다.
명시적인 `watch`가 상태 변경을 전체 View의 dirty 표시로 연결한다. 자동 dependency 추적은 없다.

노드 ID가 유지되면 retained instance를 재사용하고, 제거 뒤 다시 생성되면 mount 세대를 바꾼다.
입력 핸들은 weak owner·ID·세대를 확인한다. 제거된 노드, 종료된 View, disabled control에는 전달하지
않고, View 이동 뒤에도 기존 핸들이 같은 인스턴스를 가리킨다. 구독은 View 종료 시 해제된다.
카드 역순과 폭 변경에서도 Projects의 ID·값과 mount가 유지되는지 별도 C++ 검사에서 확인했다.

공통 코드는 domain 입력·UTF-8 helper·관찰 DTO/writer다. 상태 전달·수명·배치·재사용·paint 순회는
후보 A에만 있다. 입력 생성기는 JSON의 초기/최종 domain 값, 이벤트, 토큰, 배치 파라미터와 해시를
C++로 전달한다. Python oracle의 frame/node/paint 결과를 후보에서 읽거나 생성해 주지 않는다.
최종 Settings domain 값은 host의 assertion에만 사용한다. 실제 렌더 기록은 실행 중 View에서 읽는다.

## 실제 실행과 검증

후보 옵션만 ON, SDK probe와 경쟁 프레임워크 네 개를 OFF로 지정했다.
Windows/MSVC 19.44/Release이며 전경 창·GPU·외부 UI 엔진을 사용하지 않았다.

| 항목 | 결과 | 근거 |
|---|---|---|
| 구성·빌드 | 통과 | [configure](../../benchmarks/results/authoring-prototypes/2026-11-11/cpp-builder-configure-01.json), [build](../../benchmarks/results/authoring-prototypes/2026-11-11/cpp-builder-build-01.json) |
| 전체 headless CTest | **14/14 통과** | [전체 로그](../../benchmarks/results/authoring-prototypes/2026-11-11/cpp-builder-contracts-01.json) |
| Python 검사 | **144개 통과**, P2 도구 검사 16개 포함 | 위 CTest의 실제 unittest 출력, skip 없음 |
| C++ 엔진 검사 | **9개 시나리오 통과** | 같은 로그의 `cpp_builder_engine_contracts` |
| 별도 fresh-process 실행 | **17개 프레임 통과**: Settings 9개·Dashboard 부분 8개 | [summary](../../benchmarks/results/authoring-prototypes/2026-11-11/cpp-builder-01/summary.json), [process](../../benchmarks/results/authoring-prototypes/2026-11-11/cpp-builder-01/process.json) |
| 실제 관찰·paint 기록 | 타입·순서·값·배치·문자열·색 모두 계약과 일치 | [recording](../../benchmarks/results/authoring-prototypes/2026-11-11/cpp-builder-01/recording.json), [구조 검증](../../benchmarks/results/authoring-prototypes/2026-11-11/cpp-builder-01/validation.json) |
| 출처와 내용 감사 | 통과 | [감사](../../benchmarks/results/authoring-prototypes/2026-11-11/cpp-builder-validation-01.json), [controller](../../benchmarks/results/authoring-prototypes/2026-11-11/cpp-builder-controller-01.json) |

host는 실제 모델 값과 View 관찰값을 확인하고, collector는 새 프로세스의 성공·명령·source manifest·
실행 파일 해시·fixture 해시·전체 17단계 출력 일치를 확인한다. run summary의
`candidate_execution_verified=true`는 이 실행을 가리킨다. supplied-recording validator 자체의
`candidate_execution_verified=false` 판정은 그대로 남긴다. JSON 구조 일치만으로 출처를 인증하지 않는다.

엔진 검사는 State 복사/이동·편집 예외, 구독 중 해제·listener 예외 뒤 나머지 통지,
입력 타입·범위·한국어·잘못된 UTF-8·빈 값/초과 길이 Save, View 이동·이동 대입·종료,
재정렬 후 stable ID, unmount/remount 뒤 이전 핸들 거부, 잘못된 설명의 거부·복구,
중첩 배치와 painter 순서를 포함한다. 종료 뒤 구독자 0과 retained instance 생성/해제 수 일치도 확인했다.

## 비용과 남은 범위

- dirty View는 전체 description·callback과 배치를 재생성한다. 세부 property dependency나 subtree invalidation은 구현하지 않았다.
- stable instance 수는 유지되지만 description·문자열·DTO 복사 비용과 전체 heap allocation 수는 미측정이다.
- `State<T>`는 C++ 타입을 갖지만 generic control/event의 `Value` 타입·범위는 현재 runtime에 검사한다. compile-time 진단 품질은 후속이다.
- UI thread 한 개의 동기 사용이다. async dispatch·메모리 고갈 시 strong exception guarantee는 미구현이다.
- Paint는 사각형/문자열 의도의 기록이다. OS focus/IME/접근성·glyph shaping·실제 픽셀·GPU renderer를 검증하지 않았다.
- 사전 시작 기록이 없는 최초 구현 생산성, 순수 UI CPU/layout 시간과 GPU 시간은 미측정이다. process wall time으로 환산하지 않는다.

다음은 P2-03 DSL 후보의 parser·진단·상태·수명·배치를 자체 구현해 같은 과제로 실행하는 것이다.
DSL이 Builder 엔진을 재사용하면 독립 후보 비교로 인정하지 않는다. 두 후보의 실제 동작과 비용이
확보되기 전에는 G2와 최종 작성 방식·Core API를 판정하지 않는다.
