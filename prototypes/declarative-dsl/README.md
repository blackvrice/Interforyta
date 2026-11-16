# Candidate B — interpreted declarative DSL

P2-03의 독립 headless 후보다. Builder의 state/layout/reconciliation 엔진을 사용하지 않는다.
domain 입력과 `prototypes/common/recording.hpp`의 DTO/writer만 공유한다.
[공통 계약](../../docs/research/AUTHORING_PROTOTYPES_PROTOCOL.md)의 17개 프레임을 대상으로 한다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_CPP_BUILDER=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release -R declarative_dsl --output-on-failure
python tools/verify_authoring_candidate.py --executable out/authoring-contract/prototypes/declarative-dsl/Release/gui_authoring_declarative_dsl.exe --candidate declarative-dsl --output out/my-dsl-run
```

SDK와 경쟁 UI 프레임워크는 필요하지 않으며 실제 창을 열지 않는다.

## Source and language boundary

[settings.gui](settings.gui)와 [dashboard.gui](dashboard.gui)의 원문을 실행 파일에 포함한다.
생성기는 UTF-8 바이트를 C++ 문자열로 인코딩하며 AST/UI code/기대 frame을 생성하지 않는다.
실행 시작 시 [language.hpp](language.hpp)의 lexer/parser/type checker를 거치고 각 frame에서 AST를 해석한다.
UI를 AOT code로 변환하는 방식은 아직 구현하지 않았다.
이는 최초 interpreter 등록 당시의 상태다. 후속 [AOT 경로](AOT.md)는 같은 DSL에서 native C++ 함수를 생성한다.

```text
view dashboard {
  when status == "ready" {
    repeat card in cards {
      metric "dashboard.card." + card.id {
        layout: grid(index, select(width >= breakpoint, 3, 1), margin, card_top, gap, card_height);
        text: card.title + ": " + string(card.value);
        value: card.value;
      }
    }
  }
}
```

현재는 `view`, role/ID/property, `when`, `repeat`와 타입이 있는 named component를 지원한다.
[component 호출·scope·제한·동일 변경 과제](../../docs/research/AUTHORING_COMPONENT_PROTOCOL.md)를 참고한다.
후속 [동적 목록·버튼 고정 인자](../../docs/research/AUTHORING_DYNAMIC_LIST_PROTOCOL.md)에서는
row ID를 action에 전달하는 `button`의 `argument`와 삽입·삭제·재삽입 수명을 검증한다.
`Session::prepare`와 `record_prepared`로 평가/snapshot 설치와 caller Frame 복사를 구분할 수 있다.
기존 `frame`은 두 동작을 순서대로 수행한다. [규모별 계측 경계](../../docs/research/AUTHORING_SCALE_PROTOCOL.md)에서
DSL의 paint 생성이 prepare에 포함되는 한계를 명시한다.
후속 [환경 복사 계수·공유 대안](../../docs/research/DSL_SCOPE_PROTOCOL.md)은 evaluation scope의
전역 데이터를 읽기 전용으로 빌린다. [공유 경계·기본 승격](../../docs/research/DSL_SCOPE_BOUNDARY_PROTOCOL.md)을
검증한 CMake DSL target은 공유 정책을 기본으로 사용한다. `GUI_DSL_USE_SHARED_SCOPES=OFF`로
복사 정책을 선택할 수 있다. counter 전용과 시간 측정 binary는 분리하며 snapshot과 event 인자는 값을 소유한다.
명시적 `Schema`를 받는 Session 생성자는 처음부터 빈 collection도 지원한다.
[빈 목록·스키마 계약](../../docs/research/DSL_EXPLICIT_SCHEMA_PROTOCOL.md)의 초기화/갱신 타입 검사와
경로 진단, AOT metadata 사용 조건을 참고한다. 기존 추론 생성자는 초기 record가 필요하다.
일반 AOT 경로는 [생성 `CompiledView` 계약](../../docs/research/DSL_AOT_BINDING_PROTOCOL.md)으로
별도 선언·필수 action의 불일치를 renderer 호출 전에 검사한다. raw renderer API는 caller 책임의 고급 경로다.
표현식은 bool/int/string, 이름, `!`, `*`, `+`, `==`/`!=`/`>=`, `string`/`title`/`select`다.
산술은 음수와 overflow가 없는 int64로 제한한다. layout은 fill/fixed/stretch/grid다.
control/metric value, text, enabled, layout 인자, C++ action의 존재·입력 타입을 실행 전에 검사한다.
알 수 없는 property/binding/role, 중복 property와 repeat scope 밖의 변수 사용도 거부한다.

진단 형식은 `file:line:column: E_CODE: message`다. line/column은 1부터 시작하며 column은 UTF-8 바이트 단위다.
source/token 개수, 표현식·block 깊이, repeat/node 수에 상한을 둔다.
중복 runtime ID, 잘못된 geometry, 산술 overflow는 해석 시 위치를 포함한 진단을 낸다.

## State and lifetime

[app.hpp](app.hpp)의 C++ action registry가 domain 모델을 변경한다.
Session은 복사한 모델에 action을 적용하고 등록 schema의 타입을 확인한 뒤 revision을 갱신한다.
callback/타입 검사가 실패하면 원래 모델을 유지한다. 자동 binding 통지와 subscription은 사용하지 않는다.
각 frame에서 전체 AST를 다시 평가하고 repeat는 모델의 stable ID를 출력한다. UI node를 유지·재사용하지 않는다.

event handle은 weak Session, snapshot epoch, model revision을 확인한다.
새 frame, 모델 변경, Session 종료 뒤의 이전 handle은 `false`를 반환한다.
Session 이동은 소유권을 옮기며 이동한 원본의 접근은 거부한다. 복사는 금지한다.
Builder의 retained mount handle과 다른 실험 계약이며 OS input/focus의 일반 API가 아니다.

## Limits and remaining work

[컴포넌트 local state pilot](../../docs/research/AUTHORING_LOCAL_STATE_PROTOCOL.md)은 native host가
소유한 private UI rows를 AST/AOT component에 전달한다. 전용 DSL state 문법이나 자동 mount hook은 후속이다.

[AOT 생성 계약 변경 검사](../../docs/research/DSL_AOT_REGENERATION_PROTOCOL.md)는 metadata·실행 결과를
대조하고 실패 때 마지막 정상 생성물을 보존하는지 별도 복사본에서 검증한다. 런타임 hot reload는 별도다.

UI thread 하나의 동기 동작만 지원한다. 모델의 transaction copy, 각 frame의 AST/record 평가와
repeat/component scope 복사 비용은 이 변경에서 측정하지 않았다. module/import, 일반 style 언어,
증분 dependency, hot reload, OS input/IME/accessibility, shaping/pixel/GPU는 미구현이다.
고정 role palette로 theme를 적용한다. 일반 DSL의 완성이나 최종 문법 채택을 뜻하지 않는다.
두 후보의 같은 headless 출력만으로 생산성·runtime 우열이나 G2를 판정하지 않는다.
