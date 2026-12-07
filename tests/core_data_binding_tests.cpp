// P28-02: Property 및 데이터 바인딩 통합(One-Time/One-Way/Two-Way/One-Way-to-Source,
// ObservableDataContext 상속, ObservableCollection, ValueConverter, Validation+롤백, Command Binding, 구독 수명, 순환/재진입 안전성) 검증 테스트.

#include <graphics-ui/core/data_binding.hpp>
#include <graphics-ui/core/official_themes.hpp>

#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <variant>
#include <vector>

using namespace graphics_ui::core;

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        ++g_failures;
    }
}

} // namespace

int main() {
    auto tm_u = ThemeManager::create();
    auto tr_u = ControlTemplateRegistry::create();
    if (!tm_u || !tr_u) return 1;
    std::shared_ptr<ThemeManager> tm = std::move(*tm_u);
    std::shared_ptr<ControlTemplateRegistry> tr = std::move(*tr_u);
    (void)registerAllOfficialThemes(*tm);
    (void)tm->setTheme("fluent2.dark");

    auto host_res = UiControlHost::create(tm, tr);
    if (!host_res) return 1;
    auto& host = **host_res;

    UiElementSpec root{};
    root.id = "root"; root.control_kind = UiControlKind::panel; root.focusable = false;
    UiElementSpec lbl_once{};
    lbl_once.id = "lbl_once"; lbl_once.parent_id = "root"; lbl_once.control_kind = UiControlKind::button;
    lbl_once.layout_style.preferred_width = 160.0; lbl_once.layout_style.preferred_height = 30.0;
    UiElementSpec lbl_way = lbl_once; lbl_way.id = "lbl_way";
    UiElementSpec txt_two{};
    txt_two.id = "txt_two"; txt_two.parent_id = "root"; txt_two.control_kind = UiControlKind::text_box;
    txt_two.layout_style.preferred_width = 180.0; txt_two.layout_style.preferred_height = 30.0;
    UiElementSpec txt_tosrc = txt_two; txt_tosrc.id = "txt_tosrc";
    UiElementSpec btn_cmd = lbl_once; btn_cmd.id = "btn_cmd";
    UiElementSpec child_lbl = lbl_once; child_lbl.id = "child_lbl";

    if (!host.createElement(root) || !host.createElement(lbl_once) || !host.createElement(lbl_way) ||
        !host.createElement(txt_two) || !host.createElement(txt_tosrc) || !host.createElement(btn_cmd) ||
        !host.createElement(child_lbl)) {
        return 2;
    }

    DataBindingHost binding_host(host);
    auto root_ctx = std::make_shared<ObservableDataContext>();
    (void)root_ctx->setField("title", StateValue{std::string{"InitTitle"}});
    (void)root_ctx->setField("username", StateValue{std::string{"alice"}});
    (void)root_ctx->setField("draft", StateValue{std::string{"seed"}});
    (void)root_ctx->setField("shared_env", StateValue{std::string{"Production"}});
    binding_host.setRootDataContext(root_ctx);

    // 1) ValueConverter + ValidationRule 등록(공백/'!' 금지, 모델 저장 시 소문자 prefix 유지).
    expect(static_cast<bool>(binding_host.registerConverter(GxmlValueConverter{
        "upper_view",
        [](const StateValue& v) -> Result<StateValue> {
            const auto* s = std::get_if<std::string>(&v);
            if (!s) return std::unexpected(ErrorCode::invalid_argument);
            return StateValue{"@" + *s};
        },
        [](const StateValue& v) -> Result<StateValue> {
            const auto* s = std::get_if<std::string>(&v);
            if (!s) return std::unexpected(ErrorCode::invalid_argument);
            if (!s->empty() && (*s)[0] == '@') return StateValue{s->substr(1)};
            return StateValue{*s};
        },
    })), "Converter registered");

    expect(static_cast<bool>(binding_host.registerValidator(GxmlValidationRule{
        "no_bang",
        [](const StateValue& v) -> Result<void> {
            const auto* s = std::get_if<std::string>(&v);
            if (!s || s->find('!') != std::string::npos) return std::unexpected(ErrorCode::evaluation_failed);
            return {};
        },
        "Exclamation mark is not allowed",
    })), "Validator registered");

    // 2) 4종 바인딩 모드 연결.
    auto b_once = binding_host.bind({"lbl_once", "text", "title", BindingMode::one_time, "", ""});
    auto b_way = binding_host.bind({"lbl_way", "text", "title", BindingMode::one_way, "", ""});
    auto b_two = binding_host.bind({"txt_two", "text", "username", BindingMode::two_way, "upper_view", "no_bang", true});
    auto b_tosrc = binding_host.bind({"txt_tosrc", "text", "draft", BindingMode::one_way_to_source, "", ""});
    expect(b_once && b_way && b_two && b_tosrc, "All 4 binding modes bound");

    // 초기 반영 검증.
    expect(std::get<std::string>(host.getProperty("lbl_once", "text").value()) == "InitTitle", "One-Time initial pull");
    expect(std::get<std::string>(host.getProperty("lbl_way", "text").value()) == "InitTitle", "One-Way initial pull");
    expect(std::get<std::string>(host.getProperty("txt_two", "text").value()) == "@alice", "Two-Way initial pull via converter");
    expect(std::get<std::string>(host.getProperty("txt_tosrc", "text").value()).empty(), "One-Way-to-Source does not pull");

    // 모델 변경 -> One-Way 갱신, One-Time 불변, 동일 값 재설정 시 중복 통지 없음.
    const auto prev_notifies = root_ctx->notificationCount();
    expect(root_ctx->setField("title", StateValue{std::string{"UpdatedTitle"}}), "Model field changed");
    expect(!root_ctx->setField("title", StateValue{std::string{"UpdatedTitle"}}), "Same value suppresses redundant notify");
    expect(root_ctx->notificationCount() == prev_notifies + 1u, "Exact partial update notification count");
    expect(std::get<std::string>(host.getProperty("lbl_once", "text").value()) == "InitTitle", "One-Time stays frozen");
    expect(std::get<std::string>(host.getProperty("lbl_way", "text").value()) == "UpdatedTitle", "One-Way updated");

    // Two-Way: 실제 사용자 텍스트 입력 -> Converter -> 모델 반영 + 잘못된 입력 Validation 거부 & UI 롤백.
    expect(static_cast<bool>(host.setFocus("txt_two")), "Focus txt_two");
    expect(static_cast<bool>(host.dispatchTextInput("2")), "User types '2'");
    expect(std::get<std::string>(root_ctx->getField("username").value()) == "alice2", "Two-Way pushed converted value to model");
    expect(binding_host.lastValidationError("txt_two").empty(), "No validation error on valid input");

    expect(static_cast<bool>(host.dispatchTextInput("!")), "User types invalid '!'");
    expect(std::get<std::string>(root_ctx->getField("username").value()) == "alice2", "Invalid input rejected, model preserved");
    expect(binding_host.lastValidationError("txt_two") == "Exclamation mark is not allowed", "Validation error message recorded");
    expect(std::get<std::string>(host.getProperty("txt_two", "text").value()) == "@alice2", "UI rolled back to last valid value");

    // One-Way-to-Source: UI 입력 -> 모델 반영, 모델 변경 -> UI 미반영.
    expect(static_cast<bool>(host.setFocus("txt_tosrc")) && static_cast<bool>(host.dispatchTextInput("hello")),
           "One-Way-to-Source UI input");
    expect(std::get<std::string>(root_ctx->getField("draft").value()) == "hello", "One-Way-to-Source updated model");
    (void)root_ctx->setField("draft", StateValue{std::string{"external"}});
    expect(std::get<std::string>(host.getProperty("txt_tosrc", "text").value()) == "hello", "One-Way-to-Source ignores model pull");

    // 3) 계층 DataContext 상속 검증.
    auto child_ctx = std::make_shared<ObservableDataContext>();
    binding_host.setElementDataContext("child_lbl", child_ctx);
    auto b_inherit = binding_host.bind({"child_lbl", "text", "shared_env", BindingMode::one_way, "", ""});
    expect(static_cast<bool>(b_inherit), "Inherited DataContext binding succeeded");
    expect(std::get<std::string>(host.getProperty("child_lbl", "text").value()) == "Production", "Inherited initial value from parent");
    (void)root_ctx->setField("shared_env", StateValue{std::string{"Staging"}});
    expect(std::get<std::string>(host.getProperty("child_lbl", "text").value()) == "Staging", "Parent update propagated to child");

    // 4) ObservableCollection 검증.
    ObservableCollection col;
    std::vector<CollectionChangeKind> col_events;
    const auto col_tok = col.subscribe([&](const CollectionChangeEvent& ev) { col_events.push_back(ev.kind); });
    col.pushBack(StateValue{std::string{"A"}});
    expect(static_cast<bool>(col.insertAt(0, StateValue{std::string{"B"}})), "Collection insertAt");
    expect(static_cast<bool>(col.replaceAt(1, StateValue{std::string{"A2"}})), "Collection replaceAt");
    expect(static_cast<bool>(col.eraseAt(0)), "Collection eraseAt");
    col.clear();
    expect(col_events.size() == 5u && col_events[0] == CollectionChangeKind::added &&
           col_events[2] == CollectionChangeKind::replaced && col_events[3] == CollectionChangeKind::removed &&
           col_events[4] == CollectionChangeKind::reset, "ObservableCollection change events accurate");
    expect(col.unsubscribe(col_tok), "ObservableCollection unsubscribe");
    col.pushBack(StateValue{std::string{"Silent"}});
    expect(col_events.size() == 5u, "No notifications after unsubscribe");

    // 5) Command Binding (canExecute + 클릭 실행).
    bool allow_cmd = false;
    int cmd_runs = 0;
    expect(static_cast<bool>(binding_host.commands().registerCommand({
        "save_all",
        [&]() { ++cmd_runs; },
        [&]() { return allow_cmd; },
    })), "Command registered");
    expect(static_cast<bool>(binding_host.bindCommand("btn_cmd", "save_all")), "Command bound to btn_cmd");
    expect(static_cast<bool>(host.layout({640.0, 480.0})), "Layout before command click");
    const auto btn_bounds = host.elementBounds("btn_cmd");
    expect(btn_bounds.has_value(), "btn_cmd bounds exist");
    if (btn_bounds) {
        (void)host.dispatchPointerDown(btn_bounds->x + 10.0, btn_bounds->y + 10.0);
        (void)host.dispatchPointerUp(btn_bounds->x + 10.0, btn_bounds->y + 10.0);
        expect(cmd_runs == 0, "Command blocked when canExecute=false");
        allow_cmd = true;
        (void)host.dispatchPointerDown(btn_bounds->x + 10.0, btn_bounds->y + 10.0);
        (void)host.dispatchPointerUp(btn_bounds->x + 10.0, btn_bounds->y + 10.0);
        expect(cmd_runs == 1, "Command executed when canExecute=true");
    }

    // 6) 순환/재진입 바인딩 안전성 검증(A -> B -> A 순환).
    ObservableDataContext cycle_ctx;
    int cycle_calls = 0;
    (void)cycle_ctx.subscribe("A", [&](std::string_view, const StateValue& v) {
        ++cycle_calls;
        (void)cycle_ctx.setField("B", v);
    });
    (void)cycle_ctx.subscribe("B", [&](std::string_view, const StateValue& v) {
        ++cycle_calls;
        (void)cycle_ctx.setField("A", v); // 재진입 가드로 안전 차단되어야 함.
    });
    expect(cycle_ctx.setField("A", StateValue{std::int64_t{42}}), "Cycle entry setField succeeds");
    expect(cycle_calls == 2 && std::get<std::int64_t>(cycle_ctx.getField("B").value()) == 42,
           "Cyclic binding converges safely without infinite recursion");

    // 7) 구독 수명 안전성: unbindElement 및 destroyElement 후 모델 갱신 시 안전.
    const auto subs_before = root_ctx->subscriberCount();
    expect(binding_host.unbindElement("lbl_way") == 1u, "unbindElement removes binding");
    expect(root_ctx->subscriberCount() < subs_before, "Subscriber token unsubscribed on unbindElement");
    expect(static_cast<bool>(host.destroyElement("child_lbl")), "Destroy bound element");
    (void)root_ctx->setField("shared_env", StateValue{std::string{"AfterDestroy"}}); // 댕글링 크래시 없어야 함.

    if (g_failures == 0) {
        std::cout << "core_data_binding_contracts PASS (modes=4/4, converter=true, validation_rollback=true, "
                  << "datacontext_inherit=true, observable_collection=true, command=true, cycle_guard=true, lifetime_safe=true)\n";
        return 0;
    }
    std::cerr << "core_data_binding_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}
