#include "host.hpp"
#include "interpreted.hpp"
#include "generated_renderers.hpp"
#include <fstream>
#include <iostream>
#include <optional>

#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)
std::string json(const pc::Trace& trace) { std::ostringstream out; pc::write_trace(out, trace); return out.str(); }
dsl::Session compiled_settings() { return dsl::Session("settings.gui", "settings", dsl::settings_environment(), dsl::settings_actions(), dsl::generated::render_settings); }
dsl::Session compiled_dashboard() { return dsl::Session("dashboard.gui", "dashboard", dsl::dashboard_environment(), dsl::dashboard_actions(), dsl::generated::render_dashboard); }
int main() try {
    dsl::execution_counters = {};
    auto first = run_sessions(dsl::settings_session(), dsl::dashboard_session());
    CHECK(dsl::execution_counters.frontend_calls == 2 && dsl::execution_counters.interpreted_frames == 17);
    dsl::execution_counters = {};
    auto second = run_sessions(compiled_settings(), compiled_dashboard());
    CHECK(dsl::execution_counters.frontend_calls == 0 && dsl::execution_counters.compiled_frames == 17);
    CHECK(json(first) == json(second));
    std::cout << "passed: native/AST full fixture parity and zero AOT frontend calls\n";
    std::ifstream file(GUI_AOT_CONTRACT_PATH, std::ios::binary);
    if (!file) throw std::runtime_error("Missing AOT differential source");
    std::string contract_source((std::istreambuf_iterator<char>(file)), {});
    auto program = dsl::compile(contract_source, "aot_contract.gui", dsl::schema_of(dsl::settings_environment()), dsl::settings_actions());
    for (int value : {0, 1, 2, 3, 75}) {
        auto env = dsl::settings_environment(); env.values["volume"] = std::int64_t(value);
        std::string interpreted_error, native_error;
        dsl::Interpreter::Result interpreted, native;
        try { interpreted = dsl::Interpreter(program).run(env, 0, "test"); } catch (const dsl::Diagnostic& error) { interpreted_error = error.what(); }
        try { native = dsl::generated::render_aot_contract(env, 0, "test"); } catch (const dsl::Diagnostic& error) { native_error = error.what(); }
        CHECK(interpreted_error == native_error);
        if (value < 3) CHECK(!native_error.empty());
        else {
            CHECK(native_error.empty());
            pc::Trace a, b; a.candidate = b.candidate = "declarative-dsl"; a.frames.push_back(interpreted.frame); b.frames.push_back(native.frame);
            CHECK(json(a) == json(b));
        }
    }
    std::cout << "passed: generated diagnostics/layout/range/ID and lazy select parity\n";
    std::ifstream component_file(GUI_AOT_COMPONENT_PATH, std::ios::binary);
    std::string component_source((std::istreambuf_iterator<char>(component_file)), {});
    auto component_program = dsl::compile(component_source, "aot_component.gui", dsl::schema_of(dsl::settings_environment()), dsl::settings_actions());
    for (int value : {0, 1, 2, 3}) {
        auto env = dsl::settings_environment(); env.values["volume"] = std::int64_t(value);
        std::string ast_error, cpp_error; dsl::Interpreter::Result ast, cpp;
        try { ast = dsl::Interpreter(component_program).run(env, 0, "component"); } catch (const dsl::Diagnostic& error) { ast_error = error.what(); CHECK(error.component_calls.size() == 2); }
        try { cpp = dsl::generated::render_aot_component(env, 0, "component"); } catch (const dsl::Diagnostic& error) { cpp_error = error.what(); CHECK(error.component_calls.size() == 2); }
        CHECK(ast_error == cpp_error);
        if (value == 1 || value == 2) CHECK(!cpp_error.empty());
        else {
            CHECK(cpp_error.empty()); pc::Trace a, b; a.candidate = b.candidate = "declarative-dsl";
            a.frames.push_back(ast.frame); b.frames.push_back(cpp.frame); CHECK(json(a) == json(b));
        }
    }
    std::cout << "passed: nested component output and definition/call diagnostic parity\n";
    std::ifstream argument_file(GUI_AOT_ARGUMENT_PATH, std::ios::binary);
    CHECK(argument_file.good());
    std::string argument_source((std::istreambuf_iterator<char>(argument_file)), {});
    auto argument_program = dsl::compile(argument_source, "aot_argument.gui", dsl::schema_of(dsl::dashboard_environment()), dsl::dashboard_actions());
    auto argument_env = dsl::dashboard_environment();
    const auto ast_arguments = dsl::Interpreter(argument_program).run(argument_env, 0, "argument");
    const auto cpp_arguments = dsl::generated::render_aot_argument(argument_env, 0, "argument");
    CHECK(ast_arguments.events == cpp_arguments.events && ast_arguments.arguments == cpp_arguments.arguments);
    for (bool native : {false, true}) {
        auto bound = native ? dsl::Session("aot_argument.gui", "dashboard", argument_env, dsl::dashboard_actions(), dsl::generated::render_aot_argument)
                            : dsl::Session(argument_source, "aot_argument.gui", argument_env, dsl::dashboard_actions());
        (void)bound.frame(0, "initial");
        bool rejected = false;
        try { (void)bound.handle("projects").send(std::string("completed")); } catch (const dsl::Diagnostic& error) { rejected = error.code == "E_INPUT"; }
        CHECK(rejected && bound.handle("projects").send());
        CHECK(std::get<std::int64_t>(bound.environment().collections.at("cards").front().at("value")) == 13);
    }
    std::cout << "passed: AST/native bound row arguments and override rejection\n";
    auto session = compiled_settings(); (void)session.frame(0, "initial"); auto stale = session.handle("settings.volume");
    auto moved = std::move(session); CHECK(stale.send(std::int64_t(70))); CHECK(!stale.send(std::int64_t(1)));
    (void)moved.frame(1, "changed"); CHECK(moved.handle("settings.username").send(std::string{}));
    (void)moved.frame(2, "invalid"); CHECK(!moved.handle("settings.save").send());
    std::optional<dsl::Session::Handle> expired;
    { auto temporary = compiled_settings(); (void)temporary.frame(0, "initial"); expired = temporary.handle("settings.volume"); }
    CHECK(!expired->send(std::int64_t(30)));
    std::cout << "passed: compiled session inputs/move/epoch/teardown\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
