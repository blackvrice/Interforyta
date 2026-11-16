#include "empty_schema.hpp"
#include "generated_renderers.hpp"
#include <iostream>
#include <type_traits>
namespace d = graphics_ui::declarative_dsl;
namespace pc = graphics_ui::prototype_contract;
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
int main() try {
    const auto view = d::generated::compiled_empty_schema();
    static_assert(std::is_const_v<std::remove_reference_t<decltype(view.schema())>>);
    check(view.file() == "empty_schema.gui" && view.workload() == "empty_schema" && view.version() == 1, "Generated identity differs");
    check(view.schema().collections == d::empty_schema_declaration().collections && view.schema().values == d::empty_schema_declaration().values, "Generated schema differs");
    check(view.action_arguments() == d::ActionSchema{{"increment_entry", d::Type::string}}, "Generated action signatures differ");
    int invocations = 0;
    auto guarded = [&](int version = 1, std::string file = "empty_schema.gui", std::string workload = "empty_schema", bool renderer = true) {
        d::CompiledRenderer function;
        if (renderer) function = [&, native = view.renderer()](const d::Environment& env, int sequence, std::string event) {
            ++invocations; return native(env, sequence, std::move(event));
        };
        return d::CompiledView(version, std::move(file), std::move(workload), view.schema(), view.action_arguments(), std::move(function));
    };
    std::vector<std::string> rejections;
    auto reject = [&](const std::string& name, auto create, const std::string& code = "E_CONTRACT") {
        const int before = invocations; bool caught = false;
        try { auto session = create(); (void)session.frame(0, "must not render"); } catch (const d::Diagnostic& error) {
            caught = true; check(error.code == code, "Wrong contract diagnostic code");
            std::ostringstream row; row << "{\"case\":\"" << name << "\",\"code\":"; pc::detail::string(row, error.code);
            row << ",\"file\":"; pc::detail::string(row, error.file); row << ",\"line\":" << error.location.line << ",\"column\":" << error.location.column << ",\"message\":";
            pc::detail::string(row, error.message); row << ",\"renderer_calls\":0}"; rejections.push_back(row.str());
        }
        check(caught && invocations == before, "Rejected contract invoked renderer or was accepted");
    };
    auto model = d::empty_schema_environment();
    auto declare_case = [&](const std::string& name, auto edit) {
        auto schema = view.schema(); edit(schema);
        reject(name, [&] { return d::Session(guarded(), model, schema, d::empty_schema_actions()); });
    };
    declare_case("field_type", [](auto& schema) { schema.collections["entries"]["value"] = d::Type::string; });
    declare_case("missing_field", [](auto& schema) { schema.collections["entries"].erase("title"); });
    declare_case("extra_field", [](auto& schema) { schema.collections["entries"]["note"] = d::Type::string; });
    declare_case("missing_collection", [](auto& schema) { schema.collections.erase("tags"); });
    declare_case("extra_collection", [](auto& schema) { schema.collections["rogue"] = {}; });
    declare_case("scalar_type", [](auto& schema) { schema.values["width"] = d::Type::boolean; });
    declare_case("missing_scalar", [](auto& schema) { schema.values.erase("width"); });
    declare_case("extra_scalar", [](auto& schema) { schema.values["rogue"] = d::Type::boolean; });
    for (const std::string name : {"missing_action", "action_type", "empty_callback"}) {
        auto actions = d::empty_schema_actions();
        if (name == "missing_action") actions.erase("increment_entry");
        else if (name == "action_type") actions.at("increment_entry").argument = d::Type::integer;
        else actions.at("increment_entry").invoke = {};
        reject(name, [&] { return d::Session(guarded(), model, actions); });
    }
    reject("metadata_version", [&] { return d::Session(guarded(2), model, d::empty_schema_actions()); });
    reject("empty_file", [&] { return d::Session(guarded(1, ""), model, d::empty_schema_actions()); });
    reject("empty_workload", [&] { return d::Session(guarded(1, "empty_schema.gui", ""), model, d::empty_schema_actions()); });
    reject("empty_renderer", [&] { return d::Session(guarded(1, "empty_schema.gui", "empty_schema", false), model, d::empty_schema_actions()); });
    auto invalid = model; invalid.collections["entries"].push_back({{"id", std::string("bad")}, {"title", std::string("Bad")}, {"value", true}});
    reject("invalid_initial_record", [&] { return d::Session(guarded(), invalid, d::empty_schema_actions()); }, "E_TYPE");
    check(invocations == 0 && rejections.size() == 16, "Contract rejection matrix incomplete");
    d::execution_counters = {};
    // Additional unrelated actions do not become requirements of this compiled view.
    auto actions = d::empty_schema_actions(); actions["unrelated"] = {d::Type::boolean, {}};
    auto schema = view.schema(); auto owner = std::make_unique<d::Session>(guarded(), model, schema, actions);
    schema.collections.clear(); actions.clear();
    std::vector<pc::Frame> frames; frames.push_back(owner->frame(0, "initial"));
    owner->act("load_entries"); frames.push_back(owner->frame(1, "load_entries"));
    auto handle = owner->handle("empty.increment.alpha"); check(handle.send(), "Contract-bound button failed");
    frames.push_back(owner->frame(2, "increment_alpha")); owner->act("clear_all"); frames.push_back(owner->frame(3, "clear_all"));
    owner.reset(); check(!handle.send() && frames[1].nodes[1].text == "Alpha: 1", "Contract metadata/frames/handles did not retain ownership");
    check(invocations == 4 && d::execution_counters.frontend_calls == 0 && d::execution_counters.compiled_frames == 4 && d::execution_counters.interpreted_frames == 0, "Bound AOT execution differs");
    std::cout << "{\"schema_version\":1,\"case_id\":\"p2-dsl-aot-contract-v1\",\"protocol_sha256\":\"" << GUI_AOT_BINDING_PROTOCOL_SHA
              << "\",\"selector\":\"" << GUI_AOT_BINDING_SELECTOR << "\",\"policy\":\"" << (d::shared_scopes ? "shared-environment" : "copy-environment")
              << "\",\"metadata_version\":1,\"rejections\":[";
    for (std::size_t index = 0; index < rejections.size(); ++index) { if (index) std::cout << ','; std::cout << rejections[index]; }
    std::cout << "],\"frames\":";
    pc::detail::array(std::cout, frames, [&](const auto& frame) { pc::detail::frame(std::cout, frame); });
    std::cout << ",\"renderer_calls\":4,\"frontend_calls\":0,\"compiled_frames\":4,\"declaration_owned\":true,\"unused_actions_allowed\":true,\"teardown_handle_rejected\":true}\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
