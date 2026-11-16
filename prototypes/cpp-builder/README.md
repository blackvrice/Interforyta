# Candidate A — C++ Builder

P2-02의 독립 headless 후보다. 작성 문법이나 제품용 Core를 채택한 결과가 아니다.
[공통 계약](../../docs/research/AUTHORING_PROTOTYPES_PROTOCOL.md)의 Settings 9단계와 Dashboard 부분 8단계를 구현한다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_CPP_BUILDER=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release -R cpp_builder --output-on-failure
python tools/verify_authoring_candidate.py --executable out/authoring-contract/prototypes/cpp-builder/Release/gui_authoring_cpp_builder.exe --candidate cpp-builder --output out/my-builder-run
```

SDK와 경쟁 프레임워크는 필요하지 않다. 기존 build cache에서 그 옵션들을 켰다면 명시적으로 OFF로
구성한다. 후보 실행 파일은 인자를 받지 않으며 생성된 domain 입력으로 실행해 JSON을 stdout에 쓴다.
검사기는 새 출력 디렉터리만 사용하고 실패 process 기록도 보존한다.

## 구현 경계

- [engine.hpp](engine.hpp): `State<T>`, RAII `Subscription`, fluent `Element`, `when`/`repeat`,
  fill/fixed/stretch/grid 배치, stable ID reconciliation, 세대 번호를 가진 이벤트 핸들, theme/paint traversal.
- [app.hpp](app.hpp): 독립 Settings/Dashboard 모델, 재사용 control/metric component, 두 화면과 입력 callback.
- [main.cpp](main.cpp): domain 이벤트를 실제 View 핸들 또는 앱 모델 갱신으로 전달하고,
  retained 관찰값을 원본 모델과 확인한 뒤 17개 프레임을 기록하는 headless host.
- [입력 생성기](../../tools/authoring_inputs.py): JSON의 domain 값·이벤트·토큰·배치 파라미터·해시를 C++로 전달한다.
  Python oracle의 기대 노드/paint/frame을 생성하거나 후보에서 로드하지 않는다.

공유 코드는 domain UTF-8 helper, 입력 자료와 `prototypes/common/recording.hpp`의 DTO/writer다.
상태 전달·수명·배치·노드 유지·그리기 순회 구현은 후보 A 폴더 안에 있다.

## 상태·수명 규칙

`State<T>` 복사는 같은 cell을 공유한다. 이동은 소유권을 옮기며 moved-from 접근을 거부한다.
`update`는 복사본을 편집한 뒤 `set`한다. 편집 중 예외가 나면 원래 값을 유지한다.
`set`은 값을 먼저 적용하고 명시적으로 등록한 구독자에 알린다. 통지 중 해제된 listener는 건너뛰고,
listener가 던진 첫 예외는 나머지 listener 통지 뒤 다시 던진다. 자동 dependency 추적이나 batch transaction은 없다.

View는 복사할 수 없고 이동할 수 있다. State를 `watch`하면 전체 View를 dirty로 표시한다.
이동 뒤에도 기존 핸들은 같은 View 인스턴스를 가리킨다. 종료할 때 구독과 retained 노드를 해제한다.
핸들은 weak owner·stable ID·mount 세대 번호를 확인하며, dirty View를 갱신한 뒤 현재 callback을
호출한다. disabled·제거·다시 mount된 노드나 종료된 View의 이전 핸들은 `false`를 반환한다.
잘못된 입력 타입/값과 중복 ID·같은 ID의 role 변경·유효하지 않은 배치를 예외로 보고한다.

설명 전체를 검증한 뒤 reconciliation하므로 일반적인 잘못된 설명을 수정하면 기존 mount ID로 복구한다.
메모리 고갈 시 strong exception guarantee는 구현하지 않았다. UI thread 한 개의 동기 사용만 지원한다.

## 비용과 미완료 범위

dirty 갱신마다 전체 description과 callback을 다시 만들고 전체 노드를 배치한다. stable ID가 남으면
retained instance는 재사용하지만 description·문자열·출력 DTO의 할당까지 없다는 뜻은 아니다.
`Counters`의 created/destroyed/live는 retained instance 수이고 전체 heap allocation 측정이 아니다.
unchanged View는 description 재구성을 건너뛰지만 frame 기록은 복사한다.

OS 입력·focus·IME·접근성·텍스트 shaping·픽셀·GPU·async dispatch와 일반 layout 엔진은 미구현이다.
binding granularity·컴파일 진단·일반 API 사용성·생산성/성능 통제 비교는 후속이다.
다른 후보는 이 엔진을 재사용하지 않고 같은 외부 계약으로 독립 구현해야 한다.
## Component local state pilot

`GUI_BUILD_LOCAL_STATE=ON`의 [local_state.hpp](local_state.hpp)는 props와 scope/key별 counter를
분리한 명시적 host 실험이다. [공통 규약](../../docs/research/AUTHORING_LOCAL_STATE_PROTOCOL.md)에서
재정렬·reset·삭제/재삽입·event 수명과 실행 명령을 설명한다.
