# GraphicsUI Core 공개 계약

P4-01은 SDK 없이 빌드하고 설치할 수 있는 정적 C++23 Core를 제공한다. 공개 네임스페이스는 `graphics_ui::core`, 헤더는 `graphics-ui/core/core.hpp`, CMake 패키지와 대상은 `GraphicsUI`와 `GraphicsUI::Core`다. 개발 스냅샷 `0.0.1`에 맞춰 생성 헤더와 설치 패키지의 버전을 동일한 CMake 프로젝트 버전으로 관리한다. 배포 소비자는 정확한 버전을 선택한다. [CMake 버전 파일 계약](https://cmake.org/cmake/help/latest/module/CMakePackageConfigHelpers.html)

```cmake
find_package(GraphicsUI 0.0.1 EXACT CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE GraphicsUI::Core)
```

```cpp
#include <graphics-ui/core/core.hpp>

int main() {
    auto bytes = graphics_ui::core::ByteBuffer::create(128);
    if (!bytes) return 1;
    bytes->bytes().front() = std::byte{42};
}
```

## 오류·메모리와 소유권

- `Result<T>`는 `std::expected<T, ErrorCode>`다. 0바이트나 2의 거듭제곱이 아닌 정렬은 `invalid_argument`로 돌려주고 자원을 호출하지 않는다. 할당 중 `std::bad_alloc`은 `out_of_memory`로 변환한다. 사용자 자원의 다른 예외는 원래 타입으로 전달한다.
- `ByteBuffer::create`는 기본적으로 `std::pmr::new_delete_resource()`를 사용하고, 성공한 바이트를 0으로 초기화한다. 선택 자원은 빌린 참조이며 모든 버퍼보다 오래 살아야 한다. 기본 정렬은 `alignof(std::max_align_t)`이다.
- 버퍼는 복사를 금지하고 이동으로 단독 소유권을 전달한다. 이동된 객체는 비어 있다. 이동 대입은 받는 객체의 이전 할당을 먼저 해제한다. 반환한 span은 바이트를 빌린다. 해당 소유 할당이 해제되면 span도 만료된다. 소멸과 이동은 예외를 던지지 않으며 해제는 원래 자원·크기·정렬을 사용한다. 자원의 동시 사용 제한을 따른다. [C++ memory_resource 계약](https://eel.is/c++draft/mem.res.private)

공개 헤더와 설치 export의 의존성은 표준 C++와 이 패키지다. `GraphicsUIResearch`와 `GraphicsUI::Research`는 기존 연구 패키지·대상으로 유지한다. 창과 렌더러는 후속 단계에서 구현하고, 안정 ABI는 배포 단계에서 검증한다. [Phase 4 후속 작업](ROADMAP.md#9-phase-4--graphicsui-core)

## 컴포넌트 트리와 수명

P4-02의 `graphics-ui/core/component_tree.hpp`는 UI 소유 스레드에서 retained 트리를 마운트·갱신·제거한다. `commit()`은 부모가 자식보다 앞서는 목록을 받고 입력 순서대로 게시한다. 첫 원소는 유일한 루트다. 타입 ID는 0을 제외한 정수이고, 키는 같은 부모의 자식 사이에서 고유해야 한다. 빈 목록을 게시하면 모든 컴포넌트가 제거되며 새 트리를 다시 마운트할 수 있다.

```cpp
#include <graphics-ui/core/component_tree.hpp>
#include <array>

using namespace graphics_ui::core;

int main() {
    bool removed = false;
    auto tree = ComponentTree::create();
    const std::array<ComponentSpec, 2> nodes{{{std::nullopt, 1, 0}, {0, 2, 10}}};
    if (!tree || !(*tree)->commit(nodes)) return 1;
    const auto snapshot = (*tree)->snapshot();
    if (!snapshot) return 1;
    const auto child = snapshot->components[1].handle;
    if (!(*tree)->onUnmount(child, [&](ComponentHandle) noexcept { removed = true; })) return 1;
    return (*tree)->close() && removed ? 0 : 1;
}
```

- 타입·키·부모 인스턴스가 같으면 가시성 변경과 형제 재정렬에도 핸들을 유지한다. 상위 가시성은 하위의 유효 가시성에 반영된다. 삭제 후 재삽입, 타입 교체, 다른 부모로 이동하면 새 세대를 부여한다. `resolve()`는 제거된 핸들과 다른 트리의 핸들을 `stale_handle`로 돌려준다. `snapshot()`은 별도로 소유하는 값이며 최신 생존 여부는 `resolve()`로 조회한다.
- `commit()`은 검증과 할당을 끝낸 뒤 한 번에 게시한다. 잘못된 입력과 할당 실패는 개정·세대·등록된 콜백을 보존한다. `onUnmount()`는 게시 뒤 제거된 자손에서 조상 순으로, 같은 컴포넌트에서는 등록 순으로 실행된다. 콜백은 예외를 던지지 않아야 하며 실행이 끝나면 등록이 소유한 캡처가 해제된다. 콜백의 중첩 `commit()`은 새 개정을 게시하고 그 제거 알림을 대기열 끝에 추가한다. 각 호출은 자신이 게시한 개정을 반환한다.
- 생성한 스레드가 모든 트리 작업과 파괴를 담당한다. 다른 스레드의 호출은 `wrong_thread`를 반환한다. 파괴는 소유 스레드에서 수행해야 한다. `close()`는 내부 트리 저장소를 해제하고 재게시를 차단하며 반복 호출해도 개정을 더 올리지 않는다. 명시적으로 닫으면 콜백에서 빈 트리를 읽을 수 있다. 파괴 시에도 남은 콜백은 실행되며 콜백은 파괴 중이거나 파괴된 객체를 참조하지 않아야 한다.
- 선택한 `std::pmr::memory_resource`는 트리, 내부 대기열, 진행 중인 호출보다 오래 살아야 한다. 자원 구현은 할당·해제 중에 트리로 재진입하지 않아야 한다. 외부 스냅샷과 콜백의 값 저장은 표준 할당 정책을 따른다. `std::bad_alloc`은 `out_of_memory`로 전달한다. [컴포넌트 수명 결정](adr/0002-lifecycle.md)

<a id="component-inspection"></a>
## 컴포넌트 검사

`ComponentInspector`는 실행 중인 트리와 선택적으로 `LayoutFrame`을 읽고, 소유한 조회용 사본을 게시한다. 계층·가시성과 레이아웃의 대응은 전체 컴포넌트 핸들로 검증한다. 읽기 전용 선택은 컴포넌트의 실제 포커스와 독립적이며 같은 키의 재마운트에서는 새 세대를 선택해야 한다. [실행 예제와 계약](COMPONENT_INSPECTOR.md)

<a id="state-store"></a>
## 상태·구독·작업자 전달

`graphics-ui/core/state_store.hpp`의 `StateStore`는 `ComponentTree`와 같은 UI 스레드에서 생성하고 사용한다. `define()`은 `bool`, `std::int64_t`, 유한한 `double`, `std::string` 중 한 타입의 필드를 만든다. 선택 검증기가 초기값과 쓰기를 검사한다. `defineComputed()`는 읽기 전용 필드를 만들고, 평가 함수에 전달된 `StateReader`가 실제 읽은 필드를 추적한다. 검증기와 평가 함수는 외부 값이나 트리를 변경하지 않아야 한다. `StateReader`는 평가 중에만 사용한다.

```cpp
const auto amount = store.define(std::int64_t{2});
if (!amount) return 1;
const auto doubled = store.defineComputed(StateType::integer, [field = *amount](const StateReader& read)
    -> Result<StateValue> {
    const auto value = read.read(field);
    if (!value) return std::unexpected(value.error());
    const auto input = std::get<std::int64_t>(*value);
    if (input < 0 || input > 100) return std::unexpected(ErrorCode::invalid_argument);
    return input * 2;
});
if (!doubled) return 1;
const auto revision = store.transact(std::array{StateWrite{*amount, std::int64_t{8}}});
if (!revision) return 1;
```

- `transact()`는 필드별 타입, 중복 쓰기, 검증 결과 및 파생값을 확인한 뒤 한 개정으로 게시한다. 조건이 바뀌면 계산 값의 의존 관계를 갱신한다. 순환이나 실패는 값·의존 관계·개정을 보존한다. 계산 중 읽기 오류가 생기면 평가 함수가 그 오류를 사용하지 않아도 트랜잭션을 거부한다. 계산 재귀는 최대 128단계다. `std::bad_alloc`은 `out_of_memory`, 검증기·평가 함수가 던진 다른 예외는 `evaluation_failed`로 전달한다. 변경 없는 쓰기는 기존 개정을 반환한다.
- `subscribe()`는 등록 시점의 값을 즉시 보내지 않는다. 반환한 `StateSubscription`은 UI 스레드에서 이동하거나 해제할 수 있다. 구독자는 값이 바뀔 때 게시된 알림을 받으며, 해제되거나 컴포넌트가 제거되면 이후 알림을 받지 않는다. 알림은 개정 순서로 전달한다. 관찰자에서 요청한 쓰기는 새 개정으로 게시되며, 그 알림은 이미 대기 중인 알림 뒤에 전달된다. 관찰자는 예외를 던지지 않아야 한다.
- `inspectBindings()`는 UI 스레드에서 게시된 개정, 계산 필드가 실제로 읽은 직접 의존 관계와 구독 대상·수명을 독립 사본으로 반환한다. 캡처는 필드와 구독 메타데이터를 읽기 전용으로 복사한다. [바인딩 인스펙터](BINDING_INSPECTOR.md)
- 작업자에는 `StateSender`의 복사본을 넘긴다. `post()`는 값 메시지를 복사해 송신자들이 공유하는 유한 FIFO에 넣는다. `drain()`은 당시 대기 중인 메시지를 UI 스레드에서 순서대로 적용하고 각 메시지의 성공 개정 또는 오류를 돌려준다. 도중에 도착한 메시지는 다음 `drain()`에서 처리한다. 다른 트리 또는 제거된 세대의 메시지는 적용 전에 `stale_handle`로 거부한다. `close()`는 새 게시를 차단하고 대기 메시지와 구독을 해제한다. 트리가 먼저 파괴되면 구독과 컴포넌트 대상 메시지가 무효화된다. [상태 설계 결정](adr/0003-state.md)

<a id="input-dispatcher"></a>
## 입력 라우팅·포커스·포인터 캡처

`graphics-ui/core/input_dispatcher.hpp`의 `InputDispatcher`는 `ComponentTree`와 같은 UI 소유 스레드에서 사용한다. 호스트는 포인터 ID·논리 좌표·hit-test 결과와 정규화한 키 코드·수정 키를 제공한다. 호출 중 전달되는 `RoutedEvent`의 입력은 빌린 참조다. 핸들러는 실행 중에 입력을 복사할 수 있으며 예외를 던지지 않아야 한다.

- **라우팅**은 루트에서 대상 부모까지 capture, 대상에서 target, 대상 부모에서 루트까지 bubble 순서다. `handled`는 처리되었음을 기록하고 `stop_propagation`은 남은 방문을 중단한다. 핸들러는 상태 트랜잭션, 포커스, 캡처와 바인딩을 변경할 수 있다. 진행 중 입력이 같은 dispatcher를 다시 호출하면 `busy`를 반환한다. 각 방문 전에 현재 대상 세대와 가시성 개정을 검사한다.
- **포커스**는 `setFocusable()`로 등록한 보이는 컴포넌트에 부여한다. `moveFocus()`는 최신 게시 순서에서 숨은 대상을 건너뛰고 끝에서 순환한다. 호스트는 Tab/Shift+Tab을 이 API로 연결할 수 있다. 재정렬은 대상의 포커스를 보존한다. 삭제·교체·실효 가시성 변경은 기존 포커스와 캡처를 무효화한다.
- **포인터 캡처**는 포인터 ID별이다. 유효한 캡처는 현재 hit-test 대상보다 우선한다. 전달한 hit-test 핸들이 타 트리 또는 제거된 세대라면 이벤트를 거부한다. `up`·`cancel`은 기존 캡처를 먼저 해제하고 마지막 이벤트를 해당 대상에 보낸다. `releasePointer()`는 알림 없이 명시적으로 해제한다. 호스트의 캡처 손실은 hit-test 대상 없이 `cancel`로 전달한다.
- **단축키**는 처리되지 않고 전파가 멈추지 않은 최초 키 down에서 정확한 키·수정 키 조합을 검사한다. 포커스 대상부터 조상 순으로 첫 처리 단축키를 선택한다. 포커스가 비어 있으면 보이는 루트의 단축키만 후보가 된다. 빈 콜백을 `setHandler()` 또는 `setShortcut()`에 넘기면 해당 바인딩을 해제한다. [플랫폼 입력 결정](adr/0007-text-input.md)

```cpp
if (!input.setFocusable(save_button, true) || !input.setFocus(save_button)) return 1;
const KeyChord save{host_key_s, KeyModifiers::control};
if (!input.setShortcut(save_button, save, [&](const KeyEvent&) noexcept {
    return store.transact(save_writes).has_value();
})) return 1;
const auto result = input.dispatchKey({KeyAction::down, save});
if (!result || !result->handled) return 1;
```

<a id="layout"></a>
## 공통 Application Host

`<graphics-ui/core/application_host.hpp>`는 OS 독립 창별 tree/dispatcher session, stable logical keys, native focus/capture·물리 DPI 및 scroll, UTF-8 commit/IME preview token, clipboard callback 계약을 제공한다. `ApplicationHost`가 owner thread 및 window generation을 검증하고 native 자원은 platform host가 관리한다. 기존 독립 InputDispatcher/DocumentSession 경로는 유지한다. [공개 API, Win32 protocol 및 portable 검증](P11_APPLICATION_HOST.md). Linux의 선택형 source platform target GraphicsUI::X11Host는 Core와 별도로 native X11 window/input/XIM UTF-8/clipboard를 제공한다. [Linux native Host](P11_LINUX_X11_HOST.md).

## 레이아웃

`graphics-ui/core/layout.hpp`의 `measureLayout()`은 `ComponentSnapshot`과 컴포넌트별 `LayoutNode`를 받아 논리 단위로 크기를 계산한다. 마운트된 각 컴포넌트의 세대 핸들에 설명을 하나씩 연결한다. 설명을 제공하는 순서는 자유다. 유효 가시성이 꺼진 하위 트리는 내용 측정·배치·hit-test에서 빠진다.

```cpp
const auto snapshot = tree.snapshot();
if (!snapshot) return 1;
const LayoutConstraints viewport{{320, 320}, {240, 240}};
const auto measured = measureLayout(*snapshot, layout_nodes, viewport);
if (!measured) return 1;
const auto frame = arrangeLayout(*measured, {8, 12});
if (!frame) return 1;
const auto hit = frame->hitTest({pointer.x, pointer.y});
const auto routed = input.dispatchPointer(pointer, hit);
if (!routed) return 1;
```

- 축 제약은 유한한 최소값과 선택 최대값을 받는다. 선택 선호 크기는 제약 안에서 고정한다. 부모가 허용한 범위와 노드 자체의 제약이 겹치지 않으면 부모 범위를 따른다. 입력과 공급자가 반환하는 크기는 유한한 0 이상이어야 한다.
- Row/Column은 게시된 형제 순서로 자식 크기를 주축에 더하고 교차축 최대값을 사용한다. 각 자식은 padding을 뺀 부모 최대 크기를 제안받는다. 넘치는 크기는 오른쪽·아래 overflow로 기록한다.
- 내용 측정 함수는 여백을 제외한 양축 제약을 받아 텍스트 줄바꿈처럼 제약에 따라 달라지는 크기를 돌려줄 수 있다. Flex가 있는 트리에서는 예비 크기와 배분 후 크기에 맞춰 같은 leaf에 다른 제약을 제공할 수 있다. 측정하는 동안 입력과 설명을 변경하지 않는다. 공급자의 `Result` 오류를 전달하고 `std::bad_alloc`과 그 밖의 예외는 각각 `out_of_memory`, `evaluation_failed`로 변환한다. 좌표·크기 합이 표현 범위를 초과하면 `limit_exceeded`를 반환한다.
- `arrangeLayout()`은 측정값에서 원점을 옮겨 배치한다. 크기 제약이나 내용이 바뀌면 다시 측정한다. `LayoutFrame`은 부모 우선 깊이 순회 순서의 상자와 부모 인덱스, overflow, 조상 경계로 제한한 hit 영역을 소유한다. `hitTest()`는 뒤쪽 상자부터 왼쪽·위쪽을 포함하고 오른쪽·아래쪽을 제외하는 영역을 검사한다. 프레임에 기록한 `treeRevision()`을 사용해 현재 트리와 같은 개정의 geometry를 선택한다. [레이아웃 결정](adr/0004-layout.md)

### 균등 열 Grid

`LayoutKind::grid`에 양의 `grid_columns`를 지정한다. 표시되는 자식이 형제 순서대로 왼쪽에서 오른쪽으로 셀을 채운다. 부모 폭 제약에서 padding과 모든 열 간격을 뺀 뒤 한 열의 최대 너비를 구한다. 실제 열 너비는 가장 넓은 자식의 측정 폭과 부모 최소 폭을 충족하는 균등 너비 중 큰 값이다. 행 높이는 그 행에서 가장 큰 자식 높이를 따른다. 자식은 셀의 왼쪽 위에 자신의 측정 크기로 배치된다. `gap`은 양축에 적용하며, 마지막 행이 일부만 차도 열 폭은 동일하다. 표시되는 자식이 하나도 없는 Grid의 내용 크기는 0이다.

### 가로·세로 Flex

`LayoutKind::flex_row`와 `flex_column`은 보이는 자식을 각각 왼쪽에서 오른쪽, 위에서 아래로 한 줄에 배치한다. 교차축에서는 시작점에 맞춘다. Flex 항목의 주축 기준 크기는 `flex_basis`, 주축 선호 크기, 내재 크기 순으로 결정한다. `flex_basis`는 항목 자체의 padding을 포함하는 박스 크기다. 자동 기준 크기를 구할 때는 주축 상한 없이 교차축 제약을 적용한다.

컨테이너의 주축 크기를 정한 뒤 padding과 간격을 뺀 공간을 배분한다. 여분은 `flex_grow` 비율로 나누고 부족분은 `flex_shrink × 기준 크기` 비율로 나눈다. 기본값은 grow 0, shrink 1이다. 항목이 최소·최대에 도달하면 남은 항목에 다시 배분한다. 항목의 최소 크기나 간격을 모두 수용할 수 없으면 남은 초과량을 overflow로 기록한다.

항목과 하위 트리는 최종 주축 크기를 기준으로 측정된다. 예를 들어 가로 Flex가 텍스트에 더 좁은 폭을 배분하면 줄바꿈을 반영한 새 높이가 교차축 크기와 형제 위치 계산에 쓰인다. [Flex 배분·중첩 resize 검증](../benchmarks/results/phase6/2026-11-25/core-flex-layout-01/summary.json)

### 부분 intrinsic 측정

연속 프레임에서 같은 `LayoutCache`를 보유하고 `cache.measure(snapshot, layout_nodes, viewport)`를 호출한다. 캐시를 적용할 leaf에 `LayoutNode::intrinsic_revision`을 지정하고, 측정 함수 또는 글자·DPI·글꼴처럼 출력에 영향을 주는 입력이 바뀔 때 값을 갱신한다. 동일 핸들·가시성 개정·내용 개정·양축 내용 제안의 intrinsic 크기를 재사용한다. 개정값이 없는 leaf는 계속 매번 측정한다.

두 측정 함수는 `LayoutDiagnostics&`를 추가로 받는다. 진단은 입력 제약·최종 크기와 cache 결정, 잘못된 설명의 세대와 오류 이유를 담는다. Settings 인스펙터는 이 기록을 조회하고 프레임 재계산 이유를 표시한다. [레이아웃 디버거와 오류 재현](LAYOUT_DEBUGGER.md)

컨테이너와 최종 배치 좌표는 매번 계산한다. 캐시는 마지막 성공한 측정의 보이는 leaf에서 사용한 각 내용 제안을 보유한다. Flex의 예비 측정과 배분 후 재측정은 각각 같은 제안이 반복될 때 재사용된다. 측정 오류 뒤에는 기존 캐시를 재사용할 수 있다. 캐시는 하나의 스레드에서 사용한다. 같은 캐시로 콜백 중 재진입하면 `busy`를 반환한다. [Grid·캐시 검증 원자료](../benchmarks/results/phase6/2026-11-25/core-grid-intrinsic-cache-01/summary.json)

<a id="docking"></a>
## Dock 작업 공간

`graphics-ui/core/docking.hpp`의 `DockLayout`은 앱이 부여한 안정 패널 ID로 분할과 탭, 활성 포커스 및 분리 창을 관리한다. `arrange()`의 논리 배치와 개정이 붙은 분할 토큰을 호스트 입력에 연결한다. `save()`·`restore()`는 검증된 버전형 레이아웃을 교환한다. [독립 데모와 저장 계약](DOCKING.md)

<a id="style"></a>
## 테마와 반응형 스타일

`graphics-ui/core/style.hpp`의 `ThemeDefinition`은 이름이 있는 색상, 글꼴 ID와 크기, padding, 간격 토큰을 제공한다. 선언에서 값이나 `StyleTokenRef<T>`를 선택할 수 있다. 예를 들어 역할 `card`의 배경색을 토큰으로 지정하고 폭 420 미만에서만 간격을 줄일 수 있다.

```cpp
ThemeDefinition theme{
    {{"surface", RenderColor{24, 32, 48}}, {"gap.compact", 4.0}},
    {{StyleLayer::role, "card", {}, {.fill = StyleTokenRef<RenderColor>{"surface"}}},
     {StyleLayer::role, "card", {0, 420}, {.gap = StyleTokenRef<double>{"gap.compact"}}}}
};
StyleEngine styles;
const std::array targets{StyleNode{card, "card", {}, {}, {}, {}}};
if (!styles.reload(theme, snapshot, targets, viewport_width)) return 1;
const auto* resolved = styles.frame().find(card);
```

- 기본값에 역할 → 단일 클래스 → 활성 상태 → 인스턴스 덮어쓰기를 순서대로 적용한다. 같은 계층에서는 일치하는 규칙을 선언 순서로 적용한다. 폭의 하한은 포함하고 상한은 제외한다. 이름은 대소문자를 구분하며 ASCII 영숫자, `.`, `_`, `-`를 허용한다.
- `reload()`는 새 정의를 복사하고, 토큰 이름·타입·값, 중복 규칙과 폭 범위, 모든 규칙의 참조와 전달된 인스턴스 값을 검증한다. 오류는 토큰·속성·선택자 이름과 해당하는 경우 규칙 인덱스 또는 컴포넌트 핸들을 돌려준다. 테마 개정과 마지막 프레임은 검증 성공 시 함께 게시된다.
- `update()`는 활성 테마로 새 스냅샷, 폭과 인스턴스 값을 해석한다. 보이는 대상의 결과는 `StyleFrame::find()`로 조회하고 다음 성공한 호출까지 참조할 수 있다. 색 변경은 `paint`, 여백·간격 변경은 `layout`, 글꼴 ID나 크기 변경은 두 플래그를 설정한다. 대상 추가·제거도 두 플래그에 반영된다.
- 호스트는 padding과 간격을 `LayoutNode::style`에, 색과 글꼴을 `FillRect`·`DrawText`에 전달한다. 레이아웃이 바뀌면 새 배치를 바탕으로 그리기 명령을 다시 기록한다. 스타일 외에 뷰포트 제약, 트리와 콘텐츠 개정도 호스트가 관리한다. Settings 예제는 색상 전환 시 배치를 재사용하고 280 논리 단위 미만에서 여백과 간격을 줄인다. [P6-02 실행 원자료](../benchmarks/results/phase6/2026-11-25/core-theme-style-01/summary.json)

<a id="controls"></a>
## 기본 입력 컴포넌트

`graphics-ui/core/controls.hpp`의 `makeText()`는 해석된 스타일의 글꼴·크기·글자색을 사용해 UTF-8 문자열을 소유하는 `DrawText`를 만든다. 레이아웃 좌표, 글꼴, UTF-8 검사는 렌더 명령과 같은 규칙을 사용한다.

`Button`과 `Toggle`은 마운트된 `ComponentHandle`을 연결해 사용한다. 호스트는 디스패처와 컴포넌트의 수명을 관리하고, `setEnabled(true)`로 포커스를 허용하고, `setHandler()`로 라우팅된 입력을 전달한다. 핸들러는 컨트롤보다 먼저 해제하거나 컴포넌트를 언마운트한다. 컨트롤과 디스패처는 같은 UI 스레드에서 사용한다.

```cpp
Button save(input, save_handle);
if (!save.setEnabled(true)) return 1;
auto binding = input.setHandler(save_handle, [&](const RoutedEvent& event) noexcept -> EventReply {
    const auto action = save.handle(event);
    if (!action) {
        last_input_error = action.error();
        return {};
    }
    if (action->activated) save_requested = true;
    return action->reply;
});
if (!binding) return 1;
```

- 주 버튼 누르기는 포커스를 옮기고 포인터를 캡처한다. 같은 캡처로 실제 대상 위에서 놓았을 때 한 번 활성화한다. 취소, 바깥에서 놓기, 새 캡처로의 교체 및 가시성 변경은 이전 누르기를 활성화하지 않는다. `RoutedEvent::pointer_hit`은 실제 보이는 hit 대상이고 `pointer_capture`는 이벤트 시작 시점의 식별자다. 캡처가 없거나 키 이벤트이면 식별자는 0이다.
- 포커스가 있는 Button·Toggle은 수정키가 없는 `enter_key`와 `space_key`의 첫 key-down에 반응한다. 반복 key-down은 소비하며 추가 활성화를 일으키지 않는다. 비활성화하면 포커스를 제외하고 그 컨트롤이 획득한 캡처를 정리한다.
- `visualState(hit)`은 현재 hit와 디스패처에 따라 enabled·hovered·focused·pressed를 반환한다. `Toggle::handle(event, checked)`는 현재 값을 입력으로 받아 반대 값의 제안을 반환한다. 제안은 호스트가 `StateStore::transact()` 등으로 검증하고 게시한다.

### Slider, ComboBox와 TextInput

- `Slider::handle(event, track, range, current)`는 가로 트랙과 32비트 정수 범위·단계를 받는다. 드래그 좌표를 가장 가까운 단계로 맞추고 양 끝에서 제한한다. 단계가 범위를 정확히 나누지 않아도 마지막 끝값에 도달할 수 있다. 화살표는 단계 이동을 반복할 수 있고 Home·End는 끝값을 선택한다. 취소는 이후 제안을 중단한다. 이미 게시한 드래그 값은 상태 모델에 남는다.
- `ComboBox::handle()`은 호스트가 제공한 항목 수와 현재 선택을 받는다. Enter·Space 또는 헤더 클릭으로 목록을 열고 화살표·Home·End로 미리 선택한다. 열린 목록에서 Enter·Space 또는 호스트가 알려 준 행 클릭으로 값을 제안한다. Escape와 포커스 상실로 미리 선택을 폐기한다. 열린 동안 호스트는 항목 순서를 유지하며, 목록을 교체할 때는 `dismiss()`를 호출한다.
- `TextInput::beginInput()`은 활성·포커스 상태의 세션을 발행한다. `commit(session, utf8)`은 호스트가 전달한 전체 값을 UTF-8·단일행·바이트 길이 규칙으로 검증해 복사한다. 비활성화, 가시성·포커스 변경, 다른 디스패처의 세션은 `stale_handle`로 거부한다. 반환한 값은 호스트가 상태 트랜잭션에 게시한다.

Settings는 볼륨 Slider, 언어 ComboBox와 이름 TextInput을 사용한다. Save는 계산된 유효성에 따라 포커스·활성 상태를 갱신한다. Win32 예제는 Tab·Shift+Tab, 활성화·탐색 키, 포인터 캡처와 `WM_CHAR`의 UTF-16을 Core에 전달한다. 이름은 현재 선택에 입력하며 Backspace·Delete는 그래핌 단위로 동작한다. [Text·Button·Toggle 기록](../benchmarks/results/phase6/2026-11-25/core-text-button-toggle-01/summary.json) · [Slider·ComboBox·TextInput 기록](../benchmarks/results/phase6/2026-11-25/core-value-controls-01/summary.json)

<a id="text-editing"></a>
### TextInput 편집 엔진

`setText()`는 호스트가 소유한 전체 값을 동기화하고, 캐럿을 끝에 두며 편집 기록을 초기화한다. `setSelection(session, {anchor, caret})`는 두 방향의 선택을 받는다. 오프셋은 UTF-8 바이트 단위이고 두 끝점 모두 그래핌 경계여야 한다. 새 결합 부호나 이어진 문자가 경계를 바꾸면 편집 뒤 캐럿은 새 그래핌의 다음 경계로 이동한다.

`edit()`은 입력·삭제·클립보드·실행 취소를 현재 포커스 세션에서 처리한다. `handle(event, callbacks)`는 좌우·Home·End와 Shift 선택, Backspace·Delete, Ctrl+A/C/X/V/Z/Y 및 Ctrl+Shift+Z를 라우팅한다. 좌우 키는 원문의 논리 순서로 이동한다. `commit()`은 기존 전체 값 검증 API다.

호스트의 `publish`는 새 값을 수락하거나 거부한다. 실패하면 텍스트·선택·이력을 보존한다. 실행 취소와 다시 실행은 각각 이전 값과 방향 있는 선택을 복원하며 최대 32단계를 보관한다. 새 텍스트 변경은 redo를 비운다. 잘라내기는 클립보드 복사 후 값을 게시하므로, 게시가 거부돼도 원문이 남는다. 선택 없는 복사·잘라내기와 빈 클립보드 붙여넣기는 편집을 생성하지 않는다.

Win32 Settings는 DirectWrite 히트를 그래핌 경계로 보정하고, 포인터 드래그나 Shift 입력으로 선택을 갱신한다. DirectWrite의 범위 사각형과 캐럿을 입력 컨트롤에 클립한다. 실제 창 실행 시 `CF_UNICODETEXT`를 사용한다. 자동 검증은 주입한 클립보드, UTF-16 변환, 숨긴 창과 D3D12 화면 밖 렌더를 사용한다. [DirectWrite 캐럿](https://learn.microsoft.com/en-us/windows/win32/api/dwrite/nf-dwrite-idwritetextlayout-hittesttextposition) · [DirectWrite 선택 범위](https://learn.microsoft.com/en-us/windows/win32/api/dwrite/nf-dwrite-idwritetextlayout-hittesttextrange) · [검증 원자료](../benchmarks/results/phase7/2026-11-25/core-text-editing-01/summary.json)

`TextEdit::replacement`는 `replace_selection`에서 선택적으로 두 UTF-8 그래핌 경계를 지정한다. 네이티브 입력기가 지정한 범위를 한 번에 교체하며 실행 취소는 편집 전 현재 선택을 복원한다. 다른 편집 동작에 범위를 전달하거나 그래핌을 분할하면 `invalid_argument`를 반환한다.

`TextInput::replaceValue()`는 호스트 접근성 동작에서 현재 포커스를 이동하지 않고 값을 교체한다. UI 소유 스레드에서 마운트되고 표시된 활성 입력에 사용할 수 있다. 일반 편집과 같은 값 게시 콜백과 실행 취소 기록을 사용한다. [Windows 접근성 예제](WINDOWS_ACCESSIBILITY.md)

네이티브 조합 입력은 동일한 TextInput 모델과 포커스 세션을 사용한다. 조합 중 미리보기는 캐럿과 밑줄을 그리며 확정 결과만 현재 값과 실행 취소 기록에 반영한다. [Windows IMM32 연동](WINDOWS_IME.md) · [Linux GTK4·macOS AppKit 예제](NATIVE_TEXT_INPUT.md)

<a id="text-boundaries"></a>
## UTF-8 텍스트 경계

`graphics-ui/core/text.hpp`의 `textBoundaries(utf8)`는 원문 UTF-8의 스칼라 경계 `scalars`와 확장 그래핌 경계 `graphemes`를 바이트 오프셋으로 반환한다. 두 배열에 0과 전체 길이가 포함된다. 빈 문자열은 두 배열 모두 `{0}`을 반환한다. 분해형 `é`는 `scalars = {0, 1, 3}`, `graphemes = {0, 3}`이다. 잘못된 입력은 `invalid_argument`로 반환한다.

그래핌 규칙은 `grapheme_unicode_version`의 Unicode 17.0.0에 고정된다. 논리 편집 경계는 이 배열로 확인하고 화면 배치에는 글꼴 서비스의 클러스터를 사용한다. Windows DirectWrite의 배치 클러스터는 원문의 UTF-16 코드 단위로 표현된다. Core 설치에는 Unicode 데이터 라이선스가 포함된다. [텍스트 처리 기준](TEXT_PIPELINE.md) · [실행 원자료](../benchmarks/results/phase7/2026-11-25/core-text-pipeline-01/summary.json)

<a id="scroll"></a>
## ScrollView와 가상 ListView

`graphics-ui/core/scroll.hpp`의 `ScrollView`는 논리 단위의 뷰포트·콘텐츠 크기와 두 축의 오프셋을 보유한다. `resize()`, `scrollTo()`, `scrollBy()`는 오프셋을 유효 범위로 제한한다. `reveal()`은 콘텐츠 사각형이 보이도록 최소 이동하며, 뷰포트보다 큰 사각형은 시작 모서리를 맞춘다. `contentPoint()`는 뷰포트의 오른쪽·아래 경계 및 빈 영역을 제외하고 콘텐츠 좌표를 반환한다.

`ListView`는 고정 높이의 세로 행, 순서에 독립적인 고유 키, 단일 선택을 제공한다. `setItems()`는 키의 순서를 게시하며 중복 키를 거부한다. 항목 데이터와 행 표현은 호스트가 보유한다. `visibleRange()`의 반열린 범위만 순회하고 `visibleRow(index)`에서 뷰포트 기준 좌표와 잘린 hit 영역을 읽는다. 첫 행과 마지막 행은 부분적으로 보일 수 있다. 실제 그리기에서는 기존 `RenderNode`의 뷰포트 클립을 적용한다. `hitTest()`는 같은 뷰포트 좌표에서 포인터가 가리키는 행을 찾는다.

스크롤로 화면 밖에 나간 선택은 키로 보존되고, 키가 모델에서 제거되면 해제된다. 목록 갱신 시 맨 위 행의 키가 유지되면 행 안의 위치도 보존하며, 줄어든 콘텐츠에 대해 마지막 오프셋을 제한한다. `select()`와 `reveal()`을 따로 호출할 수 있다. 뷰포트 갱신과 개별 행 조회는 전체 목록을 순회하지 않는다. 전체 키 교체에는 검증과 조회 인덱스 생성이 필요하다.

Headless 예제 `gui_core_virtual_list`는 전체 목록의 키를 보유하고 현재 스크롤 범위의 행만 그린다. 240×96 뷰포트와 높이 18에서 각각 257프레임을 검증했다. 1만 행과 10만 행 모두 프레임당 최대 7행·14개 그리기 명령을 기록했다. 포인터를 누른 뒤 스크롤로 그 위치의 키가 바뀌면 새 행을 선택하지 않는다. 키보드로 첫·마지막 행을 표시하고 삽입·재정렬·삭제 뒤 선택과 위치를 확인한다. [예제 소스](../examples/headless/virtual_list.cpp) · [프레임 수와 원자료](../benchmarks/results/phase6/2026-11-25/core-virtual-list-01/summary.json)

<a id="data-views"></a>
## TableView와 TreeView

`graphics-ui/core/data_views.hpp`의 두 뷰는 고정 높이의 행을 사용한다. 두 뷰 모두 `rows().visibleRange()`로 현재 보이는 행만 순회할 수 있다. `select()`는 전체 모델에서 고유 키 하나를 선택하며, 필터나 접기로 가려져도 해당 키를 보존한다. 모델에서 키가 삭제되면 선택을 해제한다. `reveal()`은 현재 결과에 포함된 키로 세로 스크롤을 이동한다.

`TableView::setModel()`은 양수 폭을 가진 정수 또는 UTF-8 텍스트 열과 그 형식에 맞는 셀을 받는다. `setQuery()`는 열 하나를 오름차순·내림차순으로 정렬하고 텍스트 열 하나에 대소문자를 구분하는 부분 문자열 필터를 적용한다. 같은 값의 행은 모델 순서를 유지한다. `visibleCell()`은 현재 결과의 행·열 인덱스를 받아 가로 스크롤을 반영한 좌표와 뷰포트 안의 영역을 제공한다. 셀 값 포인터는 모델 교체 전까지 빌려 쓸 수 있다.

`TreeView::setModel()`은 입력 순서에 관계없이 부모 키를 해석하고 형제는 모델 입력 순서로 표시한다. 부모 누락, 자기 참조, 순환, 중복 키를 거부한다. `setExpanded()`로 키별 펼침 상태를 제어하고, `setFilter()`는 일치 항목과 조상을 표시한다. 필터를 지우면 저장된 펼침 상태가 적용된다. `visibleRow()`는 행 좌표와 깊이, 표시 텍스트, 하위 항목과 펼침 여부를 제공한다. 텍스트 뷰는 모델 교체 전까지 빌려 쓸 수 있다. 두 뷰 모두 유효하지 않은 모델·검색 조건을 거부할 때 이전 결과를 보존한다.

`gui_core_data_views`는 같은 두 뷰를 설치된 Core에서도 실행한다. 180×96 뷰포트와 높이 18에서 1만·10만 항목을 각각 뷰마다 33프레임씩 검사했다. 10만 항목에서 프레임당 최대 7행을 그렸고, Mock Renderer의 최대 그리기 명령은 TableView 28개, TreeView 14개였다. 계층 이동·정렬·필터·삭제 뒤 선택도 확인했다. [예제 소스](../examples/headless/data_views.cpp) · [실행 원자료](../benchmarks/results/phase6/2026-11-25/core-table-tree-01/summary.json)

<a id="rendering"></a>
## 렌더 명령과 Mock Renderer

`graphics-ui/core/render.hpp`의 `buildDisplayList()`는 `LayoutFrame`의 보이는 컴포넌트에 선택적인 `RenderNode` 설명을 연결한다. `FillRect`와 `DrawText`의 좌표는 컴포넌트 기준 논리 단위이며, 기록할 때 프레임의 절대 좌표로 변환된다. `DisplayList`는 명령과 문자열을 소유하고 배치 개정을 기록한다.

```cpp
const std::array<DrawCommand, 1> label_draws{
    DrawText{{0, 0, 120, 24}, label_font, 16, "Hello World", {255, 255, 255}}};
const std::array nodes{RenderNode{label, true, label_draws}};
const auto display = buildDisplayList(frame, nodes);
if (!display) return 1;
MockRenderer mock;
if (!mock.replay(*display)) return 1;
const auto draws = mock.recording()->draws();
```

- 설명 순서와 관계없이 `LayoutFrame`의 부모 우선 깊이 순회 순서를 따르고, 같은 컴포넌트의 그리기 순서를 유지한다. 루트의 경계는 전체 clip이 된다. `clip_to_bounds`를 켠 자식은 자신과 하위 트리를 추가로 제한한다. 그리기 설명은 해당 프레임의 유효한 세대 핸들을 사용한다.
- 사각형은 유한한 좌표와 0 이상의 크기를 받는다. `RenderColor`는 곱셈 전 RGBA 8비트 채널을 사용한다. `DrawText`는 0이 아닌 논리 글꼴 ID, 양의 글꼴 크기, 유효한 UTF-8을 받는다. Windows SDK 어댑터에서 글꼴 ID를 등록하면 DirectWrite가 수평 텍스트를 배치하고 화면 밖으로 출력한다. 편집과 국제화 검증은 Phase 7에서 추적한다. [어댑터 글꼴 등록](SDK_RENDERER.md#글꼴-등록과-글리프-아틀라스) · [Unicode UTF-8 정의와 표 3-7](https://www.unicode.org/versions/Unicode17.0.0/core-spec/chapter-3/)
- `DrawImage`는 OS/SDK와 독립적인 logical `ImageHandle{owner,generation,value}`, destination bounds, [0,1]의 양의 UV 사각형 및 straight RGBA tint를 값으로 소유한다. Paint transform은 destination에 적용하고 opacity는 tint alpha에 적용한다. Mock은 native resource를 해석하지 않고 기존 clip/painter-order 기록으로 처리한다. `DisplayList::containsImages`는 숨겨진 명령을 포함해 image presence를 표시한다. [외부 이미지/타깃 계약](P11_EXTERNAL_IMAGE_TARGET.md).
- `MockRenderer::replay()`는 display list 또는 절대 좌표 명령을 재생한다. 각 draw의 원본 명령, 누적 clip, 보이는 사각형을 기록한다. 완전히 잘렸거나 투명한 draw와 빈 텍스트는 기록에서 빠진다. 잘못된 명령·UTF-8·clip 스택은 오류를 반환하고 직전 유효 기록을 보존한다. `recording()`은 다음 성공 재생까지 유효하며, 동일한 입력은 같은 순서와 내용으로 기록된다. [렌더 결정](adr/0005-rendering.md)

<a id="visual-effects"></a>
## 표현 효과와 애니메이션

`LinearGradient`는 사각형의 가로 또는 세로 축에 두 RGBA 색을 보간한다. D3D12는 클립 전 사각형을 픽셀 경계에 맞춘 뒤 표시 영역을 잘라 그라데이션 위치를 유지한다. `DropShadow`의 `bounds`는 그림자의 진한 사각형이다. 호출자가 사각형을 원하는 위치에 두고 `radius`로 바깥쪽 선형 감쇠 범위를 정한다. 두 명령은 지정한 순서대로 그려진다. 카드 뒤에 그림자를 넣으려면 그림자 명령을 먼저 배치한다.

`RenderNode::visual`은 좌상단 기준 이동, 양수 균등 배율과 0~1 불투명도를 받는다. 자식들의 위치·배율·불투명도가 조상 값과 합성되며 글꼴 크기와 그림자 반경도 배율을 따른다. 자식 클립은 변환된 경계를 쓰고 루트 뷰포트는 레이아웃 좌표를 유지한다. 불투명도는 각 그리기 명령의 알파에 곱해진다. 이 API의 좌표 범위는 렌더링이며 입력은 `LayoutFrame`의 히트 영역을 사용한다.

`graphics-ui/core/animation.hpp`의 `VisualAnimation`은 현재 값에서 목표 `VisualState`까지 선형 또는 smoothstep으로 보간한다. 호스트가 단조 증가하는 나노초 시각을 `advance()`에 넘긴다. 반환값의 `changed`가 참이면 현재 값을 `RenderNode::visual`로 기록할 수 있고 `needs_tick`이 참이면 다음 샘플을 예약할 수 있다. `play()`를 다시 호출하면 마지막 샘플에서 새 전환을 시작한다. 0초 재생은 목표를 즉시 적용하며 `cancel()`은 마지막 샘플을 유지하고 예약을 끝낸다.

[headless 예제](../examples/headless/visual_effects.cpp)는 장면을 다시 배치하지 않고 이 값을 페인트에 연결한다. 실행마다 재생 240프레임과 종료 후 240회 갱신을 확인하며, 유휴 구간의 빌드·재생 호출은 0회였다. CPU 계측 범위는 시간 샘플링과 DisplayList 생성·Mock 재생이다. D3D12는 DPI 1.0·1.25·2.0에서 가로·세로 그라데이션, 그림자와 클립의 전체 픽셀을 비교했다. [실행 원자료](../benchmarks/results/phase6/2026-11-25/core-visual-animation-01/summary.json)

<a id="headless-examples"></a>
## Hello World·Settings 예제

`graphics-ui/core/document.hpp`의 `Document`는 타입·부모·스타일 규칙·필드와 명령 이름을 담는다. C++을 직접 작성하거나 `gxmlc.py --compile-core`로 생성한다. `DocumentSession`은 호스트의 typed 필드·명령 등록을 받아 같은 트리·입력·배치·렌더 API로 실행한다. [공통 문서의 생성과 실행](GXML_CORE_DOCUMENT.md)

`graphics-ui/core/document_ir.hpp`의 `loadDocumentIr()`는 버전형 `.guir` 바이트를 검증하고 소유권이 있는 `Document`와 레지스트리·원본 정보를 돌려준다. 원본을 읽는 도구는 `matchesDocumentIrSource()`로 개정을 검증할 수 있다. [제품 IR 계약](GXML_DOCUMENT_IR.md)

`loadDocumentBytecode()`는 문서 구성 명령에서 같은 문서를 생성한다. `loadDocumentHybrid()`는 생성한 C++ 토폴로지의 지문에 대응하는 외부 스타일·바인딩·리소스를 로드한다. 두 후보는 `DocumentSession`으로 실행한다. [배포 후보와 파일 계약](GXML_AOT_DEPLOYMENT.md)

두 예제는 `GraphicsUI::Core`의 공개 헤더로 컴포넌트를 마운트하고, 측정·배치한 뒤 Mock Renderer의 기록을 표준 출력으로 보낸다. Settings는 실제 hit-test·논리 포인터·Ctrl+S를 사용한다. 이름 편집은 호스트가 전달한 확정 문자열을 모사한다. `Save`는 예제의 상태 카운터를 갱신한다. [Hello World 소스](../examples/headless/hello_world.cpp) · [Settings 소스](../examples/headless/settings.cpp)

```powershell
$b = 'out/core-examples'
cmake -S . -B $b -DGUI_BUILD_CORE_EXAMPLES=ON -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build $b --config Release --target gui_core_hello_world gui_core_settings
ctest --test-dir $b -C Release -R '^core_(hello_world_snapshot|settings_snapshot|settings_style|settings_value|example_lifetime)_contracts$' --no-tests=error --output-on-failure
```

검사는 Hello World의 프레임과 Settings의 초기·저장 거부·저장 후 크기 변경 프레임을 등록 스냅샷과 대조한다. Windows 줄바꿈은 LF로 맞춰 비교한다. 수명 검사는 64회에 걸쳐 저장 버튼의 구독·포커스·캡처 해제, 이전 프레임 입력·대기 작업 거부, 새 세대의 저장과 유지된 볼륨 입력을 확인한다. 스타일 검사는 밝은/어두운 색 전환 시 이전 배치를 재사용하고 폭 280을 기준으로 간격이 바뀌는 것을 확인한다. 값 컨트롤 검사는 범위를 벗어난 볼륨 드래그, 언어 목록의 실제 항목 hit, 이름 값 검증과 이전 포커스 입력 거부를 확인한다. 운영체제 창·실제 IME·픽셀 출력과 영구 설정 저장은 이후 계층에서 다룬다. [기준 스냅샷](../examples/headless/snapshots)

설치 소비자로 실행하려면 아래 설치 절차의 `$prefix`를 사용한다. `examples/headless` 디렉터리만 복사해도 기존 예제를 빌드할 수 있다. 공통 화면을 함께 빌드하려면 저장소의 `fixtures`와 `tools`를 포함한 소스 트리와 Python 3.11 이상을 사용한다.

`CoreExamples` 설치 항목의 카운터 실습은 별도 프로젝트에서 `GraphicsUI::Core`만 연결한다. 버튼 입력부터 상태·배치·그리기 기록까지 실행하고, 스냅샷의 첫 번째 차이를 찾아 승인하는 과정을 따라 할 수 있다. [설치와 카운터 스냅샷 실습](SNAPSHOT_LEARNING.md)

```powershell
cmake -S examples/headless -B out/installed-examples -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$prefix"
cmake --build out/installed-examples --config Release
ctest --test-dir out/installed-examples -C Release --no-tests=error --output-on-failure
```

<a id="common-screens"></a>
## Settings·Dashboard·Editor 공통 화면과 M1

`gui_core_screens`는 `settings`, `dashboard`, `editor`, `m1` 중 하나를 실행한다. `--snapshot`을 추가하면 실제 Core DisplayList를 재생한 프레임과 클립을 볼 수 있다. 빌드 시 공통 JSON을 C++ 입력으로 생성한다. 설치한 `GraphicsUI::Core`로도 같은 fixture를 실행한다.

- Settings는 원본 입력 8개와 저장 결과를 검증한다. 32 Unicode 스칼라까지 입력할 수 있고 빈 이름은 저장을 막는다.
- Dashboard는 Grid와 ListView로 1,440px/800px 레이아웃과 10만 행을 검증한다. 400px 뷰포트에는 프레임당 최대 10행을 그렸다. 스크롤·변경·오류 복구 뒤에도 선택한 키와 바뀐 텍스트를 보존한다.
- Editor는 240/900/300px 고정 패널과 TreeView를 사용한다. 포커스 세션으로 좌표를 편집하고 논리 포인터 캡처로 드롭을 배달한다. 실제 파일 저장과 GPU Viewport를 연결하는 지점은 예제의 저장 카운터와 플레이스홀더로 제시한다.
- M1은 같은 MetricCard 렌더 함수를 네 번 사용한다. 4/2열, 20px 간격, 18px 본문과 보라색 강조를 검증했고, Latency가 24ms에서 42ms로 바뀐 뒤 테마 전환·오류·Retry를 거쳐서도 값이 유지됐다.

Dashboard와 Editor는 공통 예제 코드에서 트리 게시·스타일 적용·논리 입력·레이아웃·그리기 명령 게시를 재사용한다. 화면별로 남는 코드는 패널 구조, 렌더 내용과 편집/드롭 규칙이다. Dashboard와 M1의 차이는 변형에 해당하는 토큰과 상태 필드로 표현한다. 이 검토는 API 사용 구조를 대상으로 한다.

```powershell
$b = 'out/core-common-screens'
cmake -S . -B $b -DGUI_BUILD_CORE_EXAMPLES=ON -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build $b --config Release --target gui_core_screens
ctest --test-dir $b -C Release -R '^core_(settings|dashboard|editor|m1)_fixture_contracts$' --no-tests=error --output-on-failure
```

Windows의 고정 SDK 구성에서는 `GUI_BUILD_SDK_ADAPTER=ON`으로 `gui_sdk_common_screens`를 빌드하고 `--warp [새 출력 폴더]` 또는 `--validation`으로 실행한다. WARP가 저장한 19개 화면과 GTX 1660 SUPER validation의 색상 표본을 검사했다. 검증 범위는 호스트 논리 입력과 화면 밖 캡처다. [원자료](../benchmarks/results/phase6/2026-11-25/core-common-screens-01/summary.json) · [Dashboard 캡처](../benchmarks/results/phase6/2026-11-25/core-common-screens-01/dashboard-end-dark.png) · [Editor 캡처](../benchmarks/results/phase6/2026-11-25/core-common-screens-01/editor-final-light.png) · [M1 캡처](../benchmarks/results/phase6/2026-11-25/core-common-screens-01/m1-narrow-light.png)

기존 WARP 장치 복구 테스트가 첫 실행에서 한 번 충돌했다. 이전 커밋과 현재 빌드의 격리 재현에서는 모두 통과했고, 현재 SDK 검사 6개 전체 재실행도 통과했다. 최초 실패와 재실행 원자료를 모두 보존했다. [검증 원자료](../benchmarks/results/phase6/2026-11-25/core-common-screens-01/summary.json)

## 설치 및 검증

```powershell
$b = 'out/core-repro'
$prefix = Join-Path (Get-Location) 'out/core-prefix'
cmake -S . -B $b -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build $b --config Release --target gui_core_contract_tests gui_core_lifecycle_tests gui_core_state_tests gui_core_input_tests gui_core_layout_tests gui_core_render_tests gui_core_hello_world gui_core_settings
ctest --test-dir $b -C Release -R '^core_.*contracts$' --no-tests=error --output-on-failure
cmake --install $b --config Release --component Core --prefix $prefix
cmake -S tests/core-consumer -B out/core-consumer-repro -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$prefix"
cmake --build out/core-consumer-repro --config Release
ctest --test-dir out/core-consumer-repro -C Release --no-tests=error --output-on-failure
```

P4-01의 Windows x64 MSVC 19.44 검증에서 선택 Release 회귀 8개와 ASan Core 1개가 통과했다. Core 전용 설치 파일 7개를 공백이 있는 새 경로로 옮겨 외부 `find_package` 소비자를 빌드·실행했다. 설치된 0.0.1에 대한 0.0.2 정확 버전 요청은 구성에서 거부됐다. Research 전용 설치와 기존 소비자도 별도로 실행했다. [P4-01 Windows 검증](../benchmarks/results/phase4/2026-11-24/core-contract-01/summary.json) · [멀티플랫폼 CI 구성](../.github/workflows/core-contracts.yml)

구현 커밋 `e2f7a70`에서 Windows Server 2022, Ubuntu 24.04, macOS 15의 Core 계약·설치 소비자 검사와 GXML·GCSS 회귀가 모두 통과했다. Windows 기본 배포 구성 `BUILD_TESTING=OFF`의 Release 빌드와 Core·Research 전체 설치도 확인했다. [Core CI 실행](https://github.com/blackvrice/GraphicsUI/actions/runs/45314029486) · [GXML·GCSS CI 실행](https://github.com/blackvrice/GraphicsUI/actions/runs/45314029505)

P4-02는 Windows에서 Release 9개, Debug Core 2개, ASan Core 2개와 재배치한 외부 설치 소비자를 검증했다. 초기 Debug 실행은 메모리 부족을 주입할 때 MSVC 벡터의 반복자 메타데이터 할당이 `noexcept` 경계에서 실패해 중단됐다. 할당 실패를 반환할 수 있는 생성 경로로 수정한 뒤 전체 검사를 다시 실행했다. [P4-02 Windows 검증](../benchmarks/results/phase4/2026-11-24/component-lifecycle-01/summary.json)

P4-02 구현 커밋 `9c00730`에서 Windows Server 2022, Ubuntu 24.04, macOS 15의 Core 수명·설치 소비자 검사와 GXML·GCSS 회귀가 모두 통과했다. Windows `BUILD_TESTING=OFF`의 Release 빌드와 Core·Research 전체 설치도 확인했다. [P4-02 Core CI](https://github.com/blackvrice/GraphicsUI/actions/runs/45338726626) · [GXML·GCSS CI](https://github.com/blackvrice/GraphicsUI/actions/runs/45338726684)

P4-03은 Windows MSVC 19.44의 Release 11개, Debug Core 3개, ASan Core 3개를 통과했다. 외부 프로젝트가 재배치한 Core 패키지에서 상태·파생값·구독·작업자 큐를 실행했고, Research 전용 소비자와 정확 버전 거부도 다시 확인했다. [P4-03 Windows 검증](../benchmarks/results/phase4/2026-11-24/state-dispatch-01/summary.json)

P4-03 구현 커밋 `90a440c`에서 Windows Server 2022, Ubuntu 24.04, macOS 15의 Core 상태·설치 소비자 검사와 GXML·GCSS 회귀가 모두 통과했다. Windows `BUILD_TESTING=OFF` Release 빌드와 Core·Research 전체 설치도 확인했다. [P4-03 Core CI](https://github.com/blackvrice/GraphicsUI/actions/runs/45340734532) · [GXML·GCSS CI](https://github.com/blackvrice/GraphicsUI/actions/runs/45340734514)

P4-04는 Windows MSVC 19.44에서 Release 13개, Debug Core 4개, ASan Core 4개를 통과했다. 재배치한 패키지의 외부 프로젝트에서 키 입력 → 단축키 → 상태 트랜잭션과 트리 종료 시 입력 무효화를 확인했다. Release에는 기존 Windows 격리 입력 실험의 회귀가 포함된다. 제품 OS 호스트·실제 IME·접근성 연동은 후속 단계에서 검증한다. [P4-04 Windows 검증](../benchmarks/results/phase4/2026-11-24/input-routing-01/summary.json)

P4-04 구현 커밋 `a498692`에서 Windows Server 2022, Ubuntu 24.04, macOS 15의 Core 입력·설치 소비자 검사와 GXML·GCSS 회귀가 모두 통과했다. Windows `BUILD_TESTING=OFF` Release 빌드와 Core·Research 전체 설치도 확인했다. [P4-04 Core CI](https://github.com/blackvrice/GraphicsUI/actions/runs/45342507904) · [GXML·GCSS CI](https://github.com/blackvrice/GraphicsUI/actions/runs/45342507898)

P4-05는 Windows MSVC 19.44에서 Release 21개, Debug Core 5개, ASan Core 5개를 통과했다. Release에는 기존 DirectWrite Flex·순수 레이아웃 회귀가 포함된다. 재배치한 패키지의 외부 프로젝트에서 배치 → hit-test → 입력 라우팅과 종료 후 이전 대상 거부를 확인했다. [P4-05 Windows 검증](../benchmarks/results/phase4/2026-11-24/basic-layout-01/summary.json)

P4-05 구현 커밋 `ebb3af3`에서 Windows Server 2022, Ubuntu 24.04, macOS 15의 Core 레이아웃·설치 소비자 검사와 GXML·GCSS 회귀가 모두 통과했다. Windows `BUILD_TESTING=OFF` Release 빌드와 Core·Research 전체 설치도 확인했다. [P4-05 Core CI](https://github.com/blackvrice/GraphicsUI/actions/runs/45344155976) · [GXML·GCSS CI](https://github.com/blackvrice/GraphicsUI/actions/runs/45344155899)

P4-06은 Windows MSVC 19.44에서 Release 23개, Debug Core 6개, ASan Core 6개를 통과했다. Release에는 기존 렌더 구조 비교의 회귀가 포함된다. 재배치한 패키지의 외부 프로젝트에서 배치 프레임을 display list로 바꾸고 Mock의 도형·텍스트 클리핑을 확인했다. [P4-06 Windows 검증](../benchmarks/results/phase4/2026-11-24/render-commands-01/summary.json)

P4-06 구현 커밋 `6afb079`에서 Windows Server 2022, Ubuntu 24.04, macOS 15의 Core 렌더 기록·설치 소비자 검사와 GXML·GCSS 회귀가 모두 통과했다. Windows `BUILD_TESTING=OFF` Release 빌드와 Core·Research 전체 설치도 확인했다. [P4-06 Core CI](https://github.com/blackvrice/GraphicsUI/actions/runs/45345661196) · [GXML·GCSS CI](https://github.com/blackvrice/GraphicsUI/actions/runs/45345661245)

P4-07은 Windows MSVC 19.44에서 Release 26개, Debug Core 9개, ASan Core 9개, 설치 소비자 1개와 설치 Core로 빌드한 예제 검사 3개를 통과했다. 두 예제는 네 구성에서 줄바꿈을 맞춘 기준 스냅샷과 동일했고 Settings 수명 검사는 구성마다 64회 통과했다. **G4 PASS**를 기록했다. [P4-07 Windows 검증](../benchmarks/results/phase4/2026-11-24/headless-core-01/summary.json)

P4-07 구현 커밋 `fdbd4f9`에서 Windows Server 2022, Ubuntu 24.04, macOS 15의 Core·독립 설치·설치 예제와 GXML·GCSS 회귀가 모두 통과했다. Windows에서 `BUILD_TESTING=OFF`와 `GUI_BUILD_CORE_EXAMPLES=ON`으로 빌드한 두 Release 실행 파일도 기준 스냅샷과 일치했다. [P4-07 Core와 설치 예제 CI](https://github.com/blackvrice/GraphicsUI/actions/runs/45351325091) · [GXML·GCSS CI](https://github.com/blackvrice/GraphicsUI/actions/runs/45351325191)

## Phase 4 착수 결정

2026-11-24 사용자 지시에 따라 Phase 4 개발의 선행 승인 상태를 완료하고 P4-01에 착수했다. 기준선 작성과 착수 결정은 P3-08에 기록한다. G3의 기술 검증에는 실제 표시·IME·접근성·통합 성능·IDE/Preview의 미확보 근거가 남아 있고, 관련 작업의 실행 상태는 그대로 관리한다. [작업 상태](ROADMAP_STATUS.md#phase4-entry) · [남은 게이트 증거](PHASE3_DESIGN_BASELINE_DRAFT.md#g3-판정과-남은-검증)
