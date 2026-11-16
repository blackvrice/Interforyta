# P2-05 C++ + 외부 Style/Theme 독립 후보 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `47b3c37`.
세 번째 독립 headless 후보 Hybrid를 구현했다. 같은 **기준17단계**를 Builder·DSL AST/AOT·Hybrid의
새 process4개로 대조했고, 별도 Hybrid reload process의17 frame까지 **총85 frame**이 통과했다.
전체 회귀는 **CTest67개·Python251개**다. AOT는 DSL의 실행 대안으로, 독립 후보 수는 **3개**다.
[규약·명령](HYBRID_CPP_STYLE_PROTOCOL.md) · [출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-audit-01.json)

## 독립 구현과 작성 경계

Hybrid는 typed C++ model·transactional update·flat widget composition·layout·paint 준비·snapshot
event 수명을 자체 구현했다. 다른 두 후보의 엔진을 include/link하지 않는다. 공통 domain 입력
생성기와 recording DTO/writer·oracle/검사 도구를 공유한다. include 의존성 검사와 소스 구조를 함께 확인했다.
이 검사는 동일 출력만으로 독립성을 추론한 결과가 아니다.

C++에 Settings/Dashboard 구조, ID·text·조건/반복·binding/callback과 `setting_field`/`metric_card`
재사용 함수를 두었다. 실행 시 읽는 `.gstyle`에는 배치 metric·dark/light palette·role의 fill/ink를 둔다.
컴파일된 fixture palette/layout 상수로 외부 스타일을 대체하지 않았다. 실제 viewport와 domain model은
공통 fixture에서 온다. `GUI_BUILD_HYBRID=ON`으로 켜며 SDK/GPU는 필요하지 않다.
[기본 스타일](../../prototypes/hybrid-cpp-style/default.gstyle) · [후보 구성](../../prototypes/hybrid-cpp-style/README.md)

## 기준17단계 결과

| 실행 경로 | process | frame | 결과 |
|---|---:|---:|---|
| Builder | 1 | 17 | 기존 oracle의 node/paint 전체 일치 |
| DSL AST | 1 | 17 | frontend2/interpreted17과 동일 기록 |
| DSL AOT | 1 | 17 | frontend0/compiled17과 동일 기록 |
| Hybrid | 1 | 17 | 파일 읽기1회·style revision1·실제 frame17과 동일 기록 |

Settings의 실제 native callback 입력, 잘못된 username의 Save 거부·수정 후 Save, 한글 문자열,
테마 전환과 Dashboard의 loading/ready/error·Retry·카드 값/순서·800px 반응형을 대조했다.
이 결과는 OS input·focus/IME·실제 pixel 동등성을 뜻하지 않는다.
[Hybrid 기준 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-baseline-hybrid-01/recording.json) ·
[Builder 기준 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-baseline-builder-01/recording.json)

## 외부 스타일 변경과 실패 보존

parser가 입력 전체를 검사하고, C++ composition을 고정 viewport/state에서 preflight한 뒤 새 immutable
Sheet를 교체한다. 배치가 불가능한 margin600도 교체 전에 거부했다. parser는 파일64KiB/token4096
제한과 UTF-8·알 수 없는 이름/필수/중복/범위/색상 검사를 수행한다.

| 고정 reload 과제 | 검증한 결과 |
|---|---|
| 문법·알 수 없는 metric·중복 metric·필수 metric 누락 | 정확한 위치/메시지로 거부, 이전 Sheet/revision/frame/handle 유지 |
| 색상·palette 참조·값 범위·버전 오류 | 같은 보존 조건과 각각의 E_STYLE 진단 |
| 불가능한 layout·읽을 수 없는 파일 | preflight/IO 단계에서 거부, 모델·화면 계속 사용 |
| margin32/gap20/dark accent 변경 | 다섯 Settings control과 세 MetricCard에 반영, 이전 handle/prepared frame 무효화 |
| 주석만 다른 동일 선언 | revision 유지·기존 prepared frame/handle 유효 |
| 원본 스타일 복구 | 이전 geometry/palette로 복구, 현재 model 값과 과거 Frame 유지 |

의도한 **오류10종** 모두 이전 prepared frame을 바꾸지 않았고 기존 Save handle을 계속 사용할 수
있었다. 성공한 스타일 변경은 두 화면의 prepare를 다시 요구했다. probe는 총17 frame,
읽기 시도14회/성공4회/최종 revision3이다. 실패 뒤에도 Save model은 보존돼 마지막11을 관찰했다.
진단의 file/line/column/code/message와 전체 frame을 독립 Python oracle과 대조했다.
자연 발생 결함10건이나 생산성 시간으로 해석하지 않는다.
[reload 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-reload-01/recording.json) ·
[입력 해시·검증 요약](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-reload-01/summary.json)

native 단위 검사는 추가로 token/byte 상한·잘못된 UTF-8·중복 theme/rule/property·잘못된 event
타입/값·model rollback·disabled Save·overflow·owner 이동/종료·실패 composition의 frame/event
보존을 확인했다. C++ callback의 일반 부수 효과와 다중 thread 실행까지 보증하지 않는다.

## 출처·로드맵

Windows/MSVC19.44·Release·parallel2, SDK/경쟁 프레임워크 OFF이며 창을 열지 않았다.
고정 source commit/manifest와 실제 exe·명령·process receipt·recording·validation을 해시로 연결했다.
reload 입력13개 파일의 SHA-256을 전후 대조했고 없는 파일은 계속 없는지 확인했다.
기존 사용자 로드맵 수정은 보존했다. 원시 기록은 새 ID로 추가했다.
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-contracts-01.json)

[개발 로드맵](../ROADMAP.md)의 작업 표에는 별도 `현재 상태` 컬럼을 추가했다. 미진행/진행중/완료를
개별 작업의 검증 범위에 맞춰 표시하며 G0/G1 통과를 전체 실험·제품 완료로 확대하지 않는다.

## 남은 범위와 다음 작업

제한된 metric/palette/role 언어와 명시적 file reload다. 일반 CSS cascade/selector·자동 file watcher·
가변 데이터/임의 viewport의 reload 안전성·font/shaping·OS input·GPU는 후속이다.
구조 hot reload와 model/style 공동 transaction도 구현하지 않았다. 후보 C의 C1·동적 목록·
일반 local state 및 통제된 변경/비용 비교가 남아 있다. 성능·작성성 우열과 G2/최종 Core는 미판정이다.

다음은 후보 C에 기존 C1 component 변경 과제를 적용해 세 후보의 같은 변경 결과를 대조한다.
