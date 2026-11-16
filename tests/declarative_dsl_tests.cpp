#include "interpreted.hpp"
#include <iostream>
#include <optional>
#include <type_traits>

namespace d = graphics_ui::declarative_dsl;
namespace pc = graphics_ui::prototype_contract;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)
template<class F> void diagnostic(const std::string& code, F fn, int line = 0) {
    bool caught = false;
    try { fn(); } catch (const d::Diagnostic& error) {
        caught = true; CHECK(error.code == code && error.location.column > 0);
        if (line) CHECK(error.location.line == line);
        CHECK(std::string(error.what()).find(":" + code + ":") == std::string::npos); // Format has a separating space.
        CHECK(std::string(error.what()).find(": " + code + ": ") != std::string::npos);
    }
    CHECK(caught);
}
d::Program compile(std::string_view text) {
    return d::compile(text, "broken.gui", d::schema_of(d::settings_environment()), d::settings_actions());
}
void parser_locations() {
    diagnostic("E_PARSE", [] { (void)compile("view settings {\n label \"x\" { layout: fill() text: \"x\"; }\n}"); }, 2);
    diagnostic("E_PARSE", [] { (void)compile("view settings {\n label \"x\" { layout: fill(); text: \"unfinished\n}"); }, 2);
    diagnostic("E_PARSE", [] { (void)compile("view settings {} trailing"); });
    diagnostic("E_PARSE", [] { (void)compile("view settings { label \"x\" { layout: fill(); layout: fill(); } }"); });
    diagnostic("E_PARSE", [] { (void)compile("view settings { label \"x\" { layout: fill(); value: 9999999999999999999999; } }"); });
    diagnostic("E_PARSE", [] { (void)compile("view settings { label \"x\" { layout: fill(); text: \"\\q\"; } }"); });
}
void static_types() {
    for (const auto source : {
        "view settings { label \"x\" { layout: fill(); text: 1; } }",
        "view settings { when 1 {} }",
        "view settings { label \"x\" { layout: stretch(true,0,32); } }",
        "view settings { label \"x\" { layout: fill(); text: \"x\" + 1; } }",
        "view settings { slider \"x\" { layout: fill(); value: volume; on: \"set_dark\"; } }",
        "view settings { slider \"x\" { layout: fill(); value: true; } }",
        "view settings { label \"x\" { layout: fill(); text: string(); } }",
        "view settings { label \"x\" { layout: fill(); value: select(true,1,\"a\"); } }"}) {
        diagnostic("E_TYPE", [&] { (void)compile(source); });
    }
}
void unknown_names() {
    for (const auto source : {
        "view settings { when false { label \"x\" { layout: fill(); text: misspelled; } } }",
        "view settings { label \"x\" { layout: fill(); colour: \"red\"; } }",
        "view settings { widget \"x\" { layout: fill(); } }",
        "view settings { repeat row in missing {} }",
        "view settings { button \"x\" { layout: fill(); on: \"missing\"; } }"}) {
        diagnostic("E_NAME", [&] { (void)compile(source); });
    }
    auto env = d::dashboard_environment();
    diagnostic("E_NAME", [&] { (void)d::compile("view dashboard { repeat card in cards {} label \"x\" {layout:fill();text:card.title;} }",
        "scope.gui", d::schema_of(env), {}); });
}
void text_and_precedence() {
    d::Session session(R"GUI(view settings {
      label "}" {layout:fill();text:"한글\"\n";value:2+3*4;}
      when !false {label "true" {layout:fixed(0,0,100,32);text:select(3>=2,"yes","no");}}
    })GUI", "unicode.gui", d::settings_environment(), {});
    auto frame = session.frame(0, "test");
    CHECK(frame.nodes.size() == 2 && frame.nodes[0].id == "}");
    CHECK(frame.nodes[0].text == "한글\"\n" && std::get<std::int64_t>(frame.nodes[0].value) == 14);
    CHECK(frame.nodes[1].id == "true" && frame.nodes[1].text == "yes");
}
void runtime_layout_and_ids() {
    for (const auto source : {"view settings {label \"x\" {layout:grid(0,0,0,0,0,32);}}",
                             "view settings {label \"x\" {layout:stretch(9999,0,32);}}"}) {
        d::Session session(source, "layout.gui", d::settings_environment(), {});
        diagnostic("E_LAYOUT", [&] { (void)session.frame(0, "test"); });
    }
    d::Session duplicates("view settings {label \"x\" {layout:fill();} label \"x\" {layout:fill();}}", "ids.gui", d::settings_environment(), {});
    diagnostic("E_ID", [&] { (void)duplicates.frame(0, "test"); });
    d::Session overflow("view settings {label \"x\" {layout:fill();value:9223372036854775807*2;}}", "range.gui", d::settings_environment(), {});
    diagnostic("E_RANGE", [&] { (void)overflow.frame(0, "test"); });
}
void input_and_rollback() {
    auto session = d::settings_session();
    (void)session.frame(0, "initial");
    diagnostic("E_INPUT", [&] { session.handle("settings.volume").send(true); });
    bool rejected = false;
    try { session.handle("settings.volume").send(std::int64_t(101)); } catch (const std::invalid_argument&) { rejected = true; }
    CHECK(rejected && std::get<std::int64_t>(session.environment().values.at("volume")) == 50);
    auto env = d::settings_environment(); auto actions = d::settings_actions();
    actions["bad"] = {d::Type::null_value, [](d::Environment& next, const pc::Value&) { next.values["volume"] = true; }};
    d::Session invalid(authoring_source::settings, "settings.gui", env, actions);
    diagnostic("E_TYPE", [&] { invalid.act("bad"); });
    CHECK(std::get<std::int64_t>(invalid.environment().values.at("volume")) == 50);
}
void stale_handles_and_validation() {
    auto session = d::settings_session();
    (void)session.frame(0, "initial");
    auto old = session.handle("settings.username");
    CHECK(old.send(std::string{}));
    CHECK(!old.send(std::string("stale"))); // A model revision invalidates the old snapshot.
    auto frame = session.frame(1, "empty");
    CHECK(!session.handle("settings.save").send());
    CHECK(frame.nodes.back().id == "settings.validation");
    CHECK(session.handle("settings.username").send(std::string("홍길동")));
    (void)session.frame(2, "valid");
    CHECK(session.handle("settings.save").send());
    CHECK(std::get<std::int64_t>(session.environment().values.at("save_count")) == 1);
    (void)session.frame(3, "save");
    auto handle = session.handle("settings.volume");
    (void)session.frame(4, "same model new snapshot");
    CHECK(!handle.send(std::int64_t(1))); // A newly evaluated frame has a new epoch too.
}
void session_lifetime() {
    static_assert(!std::is_copy_constructible_v<d::Session> && std::is_nothrow_move_constructible_v<d::Session>);
    std::optional<d::Session::Handle> handle;
    {
        auto session = d::settings_session(); (void)session.frame(0, "initial");
        handle = session.handle("settings.volume");
        auto moved = std::move(session);
        bool rejected = false;
        try { (void)session.environment(); } catch (const std::logic_error&) { rejected = true; }
        CHECK(rejected && handle->send(std::int64_t(70)));
        CHECK(std::get<std::int64_t>(moved.environment().values.at("volume")) == 70);
    }
    CHECK(!handle->send(std::int64_t(80)));
    auto first = d::settings_session(), second = d::settings_session();
    (void)first.frame(0, "first"); (void)second.frame(0, "second");
    auto obsolete = first.handle("settings.volume"), kept = second.handle("settings.volume");
    first = std::move(second);
    CHECK(!obsolete.send(std::int64_t(1)) && kept.send(std::int64_t(60)));
    std::unique_ptr<d::Session> released;
    bool completed = false;
    auto actions = d::settings_actions();
    actions["release"] = {d::Type::null_value, [&](d::Environment& env, const pc::Value&) {
        released.reset(); env.values["volume"] = std::int64_t(45); completed = true;
    }};
    released = std::make_unique<d::Session>(authoring_source::settings, "release.gui", d::settings_environment(), actions);
    (void)released->frame(0, "initial");
    auto expired = released->handle("settings.volume");
    released->act("release");
    CHECK(!released && completed && !expired.send(std::int64_t(1)));
}
void repeat_reorder_and_recovery() {
    auto session = d::dashboard_session();
    session.act("loading_to_ready"); session.act("reverse_cards"); session.act("update_projects");
    auto frame = session.frame(0, "reorder");
    CHECK(frame.nodes.back().id == "dashboard.card.projects" && std::get<std::int64_t>(frame.nodes.back().value) == 13);
    CHECK(frame.nodes.back().bounds.x == 962 && frame.nodes.back().bounds.width == 453);
    session.act("resize_800"); session.act("switch_light");
    frame = session.frame(1, "resize");
    CHECK(frame.nodes.back().bounds.y == 292 && frame.nodes.back().bounds.width == 752 && frame.paint[0].color == "#f3f6fb");
    session.act("connection_error"); frame = session.frame(2, "error");
    auto retry = session.handle("dashboard.retry");
    CHECK(frame.nodes.size() == 4 && retry.send());
    frame = session.frame(3, "retry");
    CHECK(frame.nodes.back().text == "Projects: 13" && !retry.send());
}
void limits() {
    diagnostic("E_LIMIT", [] { (void)compile(std::string(131073, ' ')); });
    diagnostic("E_LIMIT", [] { (void)compile("view settings { when " + std::string(66, '!') + "true {} }"); });
    auto env = d::dashboard_environment();
    env.values["status"] = std::string("ready");
    auto record = env.collections.at("cards").front();
    env.collections["cards"].assign(4097, record);
    d::Session session(authoring_source::dashboard, "limit.gui", env, d::dashboard_actions());
    diagnostic("E_LIMIT", [&] { (void)session.frame(0, "limit"); });
}
int main() try {
    for (auto [name, run] : {std::pair{"parser positions/escapes", parser_locations}, {"static property/action types", static_types},
             {"unknown names/scopes", unknown_names}, {"Unicode/precedence", text_and_precedence},
             {"layout/ID/arithmetic rejection", runtime_layout_and_ids}, {"typed inputs/model rollback", input_and_rollback},
             {"stale epochs/validation", stale_handles_and_validation}, {"Session move/destruction", session_lifetime},
             {"repeat/reorder/theme/recovery", repeat_reorder_and_recovery}, {"parser/runtime limits", limits}}) {
        run(); std::cout << "passed: " << name << '\n';
    }
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
