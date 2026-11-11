# P2-03 독립 DSL 후보 결과

실행일: **2026-11-11 · Asia/Seoul**. 소스: 최초 `fb12691`, Session 해제 보완 `57a0612`.
**Settings/Dashboard 부분 과제의 headless DSL 후보 구현·검증 완료**.
동일 소스의 Builder와 DSL을 새 프로세스에서 실행해 **17개 프레임·논리 노드 110개·paint 명령 203개**의
일치를 확인했다. 생산성·성능 비교나 G2·최종 문법/내부 구조의 선정은 아직 하지 않았다.
[공통 계약](AUTHORING_PROTOTYPES_PROTOCOL.md) · [후보 소스·문법·제한](../../prototypes/declarative-dsl/README.md)
후속 [P2-04 AOT 구현·비용 pilot](DSL_AOT_REPORT.md)에서 native C++ 실행 대안을 추가했다.
아래는 최초 AST 후보와 두 독립 작성 후보를 대조한 당시의 기록이다.

## 구현과 독립성

`settings.gui`와 `dashboard.gui`에 노드·속성·조건·반복·표현식·layout·C++ action 연결을 작성했다.
별도 C++ lexer/parser가 AST를 만들고, binding/속성/control 값/layout/action 타입을 확인한다.
파일명·행·열과 오류 코드를 내며, 열은 1부터 시작하는 UTF-8 바이트 위치다.
예상하지 못한 문법, 잘못된 이름/타입, scope 이탈과 중복 property는 frame 평가 전에 거부한다.
중복 runtime ID·무효한 geometry·산술 overflow는 평가 중 진단한다.

DSL 파일은 원문 바이트를 C++ 문자열로 포함한다. 생성기는 AST·UI code·기대 frame을 만들지 않는다.
실행 시 AST를 해석하며 **UI AOT 생성은 미구현**이다. Python oracle의 node/paint 결과를 후보에서
로드하지 않는다. host는 실행한 모델과 관찰값을 확인하고 별도 collector가 전체 공통 계약과 대조한다.

두 후보가 공유하는 것은 domain 입력·UTF-8 helper·공통 DTO/writer다. DSL의 target/include에는
Builder 엔진이 없으며 상태·배치·렌더 순회 구현도 별도다. 아래 차이는 source 검토 결과다.

| 항목 | Builder 후보 A | DSL 후보 B |
|---|---|---|
| 작성·평가 | C++ fluent description, 명시적 watch | `.gui` parser/type checker, AST 해석 |
| 상태 변경 | shared typed cell과 RAII 구독 | C++ action registry, 모델 복사·schema 검사·revision |
| 노드 수명 | stable ID retained instance와 mount 세대 | 매 frame 관찰 재생성, 모델 record의 stable ID 출력 |
| 입력 핸들 | weak owner·ID·mount 세대 | weak Session·snapshot epoch·model revision |
| 배치·그리기 | 후보 A의 layout/reconciliation/traversal | 후보 B의 AST layout 함수 평가·직접 paint 기록 |
| 남은 비용 | 전체 description/callback 재구성과 배치·DTO 복사 | 전체 AST 재평가·모델 transaction/scope 복사 |

문법과 내부 엔진을 함께 바꿨으므로 향후 시간 차이를 문법만의 효과로 해석할 수 없다.
이번 비교는 동일 외부 관찰의 정확성을 확인했다. named component 추출/재사용과 진단·변경 과제의
통제 비교는 아직 실행하지 않았다. DSL의 named component/module 기능도 후속이다.

## 실제 실행과 회귀

Windows/MSVC 19.44/Release이며 두 후보만 ON, SDK probe·경쟁 프레임워크 네 개는 OFF다.
전경 창·실제 GPU·OS 입력을 사용하지 않았다.

| 항목 | 결과 | 근거 |
|---|---|---|
| 구성·빌드 | 통과 | [configure](../../benchmarks/results/authoring-prototypes/2026-11-11/dsl-configure-02.json), [build](../../benchmarks/results/authoring-prototypes/2026-11-11/dsl-build-02.json) |
| 전체 headless CTest | **16/16 통과** | [전체 로그](../../benchmarks/results/authoring-prototypes/2026-11-11/dsl-contracts-02.json) |
| Python 검사 | **145개 통과**, P2 도구 검사 17개 포함 | 위 CTest의 unittest 출력, skip 없음 |
| C++ 후보 검사 | Builder 9개·DSL **10개 시나리오 통과** | 같은 로그의 두 후보 계약 검사 |
| DSL 별도 fresh-process | **17개 프레임 통과** | [summary](../../benchmarks/results/authoring-prototypes/2026-11-11/declarative-dsl-02/summary.json), [process](../../benchmarks/results/authoring-prototypes/2026-11-11/declarative-dsl-02/process.json), [원시 기록](../../benchmarks/results/authoring-prototypes/2026-11-11/declarative-dsl-02/recording.json) |
| 같은 소스의 Builder 재실행 | **17개 프레임 통과** | [summary](../../benchmarks/results/authoring-prototypes/2026-11-11/cpp-builder-dsl-baseline-02/summary.json), [process](../../benchmarks/results/authoring-prototypes/2026-11-11/cpp-builder-dsl-baseline-02/process.json), [원시 기록](../../benchmarks/results/authoring-prototypes/2026-11-11/cpp-builder-dsl-baseline-02/recording.json) |
| 관찰·출처 대조 | **17개 프레임 전체 일치** | [대조·감사](../../benchmarks/results/authoring-prototypes/2026-11-11/dsl-comparison-02.json) |

frame별 순서·값·타입·문자열·enabled·조건부 노드·좌표·색·paint 순서를 모두 비교했다.
두 native receipt의 source/fixture/binary 해시와 recording/validation/summary 해시도 대조했다.
이 내부 일관성 검사가 독립된 사람의 검토나 외부 실행 인증을 대신하지는 않는다.

DSL 시나리오는 문법·문자열 escape·오류 위치, 속성/action 타입, 알 수 없는 이름과 scope,
한글/연산 우선순위, layout/ID/산술 거부, 입력 타입과 모델 rollback, epoch/validation,
Session 이동/종료, repeat 재정렬/테마/오류 복구, parser/runtime 한도를 검사했다.
C++ callback 실행 중 공개 Session이 해제되어도 호출이 끝날 때까지 내부 상태를 유지하도록 보완하고
해당 시나리오를 포함해 전체 회귀와 두 후보 실행을 `02`에 다시 보존했다. 보완 전 `01` 기록도 남겼다.
소스 생성기는 잘못된 문법도 변환 없이 포함하며 한글·따옴표·역슬래시·CRLF 바이트를 보존하는지
Python 검사에서 확인했다. 실제 문법 판정은 C++ 후보가 담당한다.

## 미완료와 다음 단계

P2-04의 AOT 대안, runtime 평가/메모리·빌드·배포·진단 비용 비교가 다음이다.
이번 자료에는 최초 구현 시간이나 UI CPU/layout/GPU 성능 표본이 없다. process wall time을
작성 생산성·UI frame time으로 바꾸거나 두 후보의 순위를 매기지 않는다.
DSL은 단일 수준 repeat와 정해진 role palette·layout 함수의 실험 언어다. 일반 component/style 언어,
증분 dependency, hot reload, OS 입력/IME/접근성, shaping/픽셀/GPU는 남아 있다.
두 후보의 확장·변경·수명·비용 근거를 보강한 뒤 G2를 검토한다. 제품용 Core 승격은 이후다.
