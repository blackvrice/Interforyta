#include "interpreted.hpp"
#include <iostream>

namespace d = graphics_ui::declarative_dsl;
namespace pc = graphics_ui::prototype_contract;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)
template<class F> void rejects(const char* code, F fn) {
    bool caught = false;
    try { fn(); } catch (const d::Diagnostic& error) { caught = true; CHECK(error.code == code && error.location.line > 0 && error.location.column > 0); }
    CHECK(caught);
}
void compile(std::string_view source) { (void)d::compile(source, "components.gui", d::schema_of(d::dashboard_environment()), d::dashboard_actions()); }
int main() try {
    for (const auto source : {
        "component Item(key:string, key:string) {} view dashboard {}",
        "component Item(key:string) {} component Item(key:string) {} view dashboard {}",
        "component Item(status:string) {} view dashboard {}",
        "component Item(key:string) {label key {layout:fill();text:card.title;}} view dashboard {}",
        "view dashboard { use Missing(); }"}) rejects("E_NAME", [&] { compile(source); });
    for (const auto source : {
        "component Item(key:float) {} view dashboard {}",
        "component Item(key:string) {} view dashboard {use Item(1);}",
        "component Item(key:string) {} view dashboard {use Item();}"}) rejects("E_TYPE", [&] { compile(source); });
    for (const auto source : {
        "view dashboard {button \"x\" {layout:fill();argument:\"projects\";}}",
        "view dashboard {label \"x\" {layout:fill();on:\"increment_card\";argument:\"projects\";}}",
        "view dashboard {button \"x\" {layout:fill();on:\"increment_card\";argument:1;}}"}) rejects("E_TYPE", [&] { compile(source); });
    rejects("E_COMPONENT", [] { compile("component A() {use B();} component B() {when false {use A();}} view dashboard {}"); });
    std::string deep;
    for (int index = 0; index < 34; ++index) deep += "component C" + std::to_string(index) + "() {" +
        (index == 33 ? "" : "use C" + std::to_string(index + 1) + "();") + "}\n";
    rejects("E_LIMIT", [&] { compile(deep + "view dashboard {use C0();}"); });
    std::cout << "passed: component signatures/arity/types/scope/recursion/depth\n";
    auto source = R"GUI(component Inner(key:string, caption:string) {
        label key {layout:fill();text:caption;}
      }
      component Outer(key:string, caption:string) {use Inner(key,caption);}
      view dashboard {repeat card in cards {use Outer(card.id,card.title);}})GUI";
    auto env = d::dashboard_environment();
    d::Session session(source, "reuse.gui", env, d::dashboard_actions());
    auto frame = session.frame(0, "initial");
    CHECK(frame.nodes.size() == 3 && frame.nodes.front().id == "projects" && frame.nodes.front().text == "Projects");
    session.act("reverse_cards"); frame = session.frame(1, "reverse");
    CHECK(frame.nodes.back().id == "projects" && frame.nodes.back().text == "Projects");
    std::cout << "passed: nested component reuse and explicit repeat arguments\n";
    d::Session duplicate(R"GUI(component Item(key:string) {label key {layout:fill();}}
        view dashboard {use Item("same");use Item("same");})GUI", "duplicate.gui", env, {});
    bool caught = false;
    try { (void)duplicate.frame(0, "test"); } catch (const d::Diagnostic& error) {
        caught = true; CHECK(error.code == "E_ID" && error.component_calls.size() == 1 && error.component_calls[0].name == "Item");
        CHECK(error.location.line == 1 && error.component_calls[0].at.line == 2);
    }
    CHECK(caught);
    std::cout << "passed: duplicate component IDs retain definition and call locations\n";
    auto settings = d::settings_environment();
    std::unique_ptr<d::Session> reentrant;
    auto actions = d::settings_actions();
    actions["replace_snapshot"] = {d::Type::string, [&](d::Environment& next, const pc::Value& value) {
        (void)reentrant->frame(1, "inside action");
        CHECK(std::get<std::string>(value) == std::get<std::string>(settings.values.at("username")));
        next.values["username"] = value;
    }};
    reentrant = std::make_unique<d::Session>("view settings {button \"bound\" {layout:fill();on:\"replace_snapshot\";argument:username;}}",
                                           "reentrant.gui", settings, actions);
    (void)reentrant->frame(0, "initial");
    CHECK(reentrant->handle("bound").send());
    std::cout << "passed: bound event argument survives snapshot replacement inside callback\n";
    auto staged = d::settings_session(); bool needs_prepare = false;
    try { (void)staged.record_prepared(); } catch (const std::logic_error&) { needs_prepare = true; }
    CHECK(needs_prepare); staged.prepare(0, "initial");
    auto copied = staged.record_prepared(); copied.nodes.clear(); CHECK(!staged.record_prepared().nodes.empty());
    CHECK(staged.handle("settings.volume").send(std::int64_t(65))); needs_prepare = false;
    try { (void)staged.record_prepared(); } catch (const std::logic_error&) { needs_prepare = true; }
    CHECK(needs_prepare); staged.prepare(1, "changed");
    const auto changed = staged.record_prepared();
    CHECK(std::get<std::int64_t>(std::find_if(changed.nodes.begin(), changed.nodes.end(), [](const auto& node) { return node.id == "settings.volume"; })->value) == 65);
    std::cout << "passed: prepared snapshot rejects stale model and returns owned frame copies\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
