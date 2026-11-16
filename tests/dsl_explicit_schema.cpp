#include "empty_schema.hpp"
#include "generated_renderers.hpp"
#include <fstream>
#include <iostream>
namespace d = graphics_ui::declarative_dsl;
namespace pc = graphics_ui::prototype_contract;
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
std::string wire(const pc::Frame& frame) { std::ostringstream stream; pc::detail::frame(stream, frame); return stream.str(); }
int main() try {
    std::ifstream input(GUI_SCHEMA_SOURCE_PATH, std::ios::binary); check(input.good(), "Missing explicit-schema source");
    const std::string source((std::istreambuf_iterator<char>(input)), {});
    auto env = d::empty_schema_environment(); auto schema = d::empty_schema_declaration();
    check(env.collections.at("entries").empty() && env.collections.at("tags").empty(), "Initial collections are not empty");
    d::execution_counters = {};
#ifdef GUI_DSL_AOT
    auto owner = std::make_unique<d::Session>("empty_schema.gui", "empty_schema", env, schema, d::empty_schema_actions(), d::generated::render_empty_schema);
    constexpr auto mode = "cpp-aot";
#else
    auto owner = std::make_unique<d::Session>(source, "empty_schema.gui", env, schema, d::empty_schema_actions());
    constexpr auto mode = "ast-interpreter";
#endif
    // The declaration is owned by the Session, not borrowed from the caller.
    schema.collections.clear(); schema.values.clear();
    std::vector<std::string> steps; int sequence = 0; int rejected = 0;
    auto capture = [&](const std::string& event, bool stale = false) {
        auto result = owner->frame(sequence++, event);
        steps.push_back("{\"event\":\"" + event + "\",\"status\":\"frame\",\"handle_rejected\":" + (stale ? "true" : "false") + ",\"frame\":" + wire(result) + '}');
        return result;
    };
    const auto initial = capture("initial"); const auto initial_wire = wire(initial);
    owner->act("load_entries"); (void)capture("load_entries"); owner->act("load_tags"); (void)capture("load_tags");
    check(owner->handle("empty.increment.alpha").send(), "Alpha button did not dispatch"); (void)capture("increment_alpha");
    auto kept = owner->handle("empty.increment.alpha");
    auto reject = [&](const std::string& event) {
        const auto before = owner->environment(); const auto snapshot = wire(owner->record_prepared()); bool caught = false;
        try { owner->act(event); } catch (const d::Diagnostic& error) {
            caught = true; check(error.code == "E_TYPE", "Wrong schema diagnostic code"); std::ostringstream step;
            step << "{\"event\":\"" << event << "\",\"status\":\"rejected-update\",\"diagnostic\":{\"file\":\"empty_schema.gui\",\"code\":\"E_TYPE\",\"line\":"
                 << error.location.line << ",\"column\":" << error.location.column << ",\"message\":";
            pc::detail::string(step, error.message); step << "},\"model_preserved\":true,\"snapshot_preserved\":true}"; steps.push_back(step.str());
        }
        check(caught && owner->environment().values == before.values && owner->environment().collections == before.collections
              && wire(owner->record_prepared()) == snapshot, "Rejected schema update changed model or snapshot"); ++rejected;
    };
    reject("bad_record_type"); check(kept.send(), "Rejected update invalidated current bound handle"); (void)capture("post_reject_click");
    for (const std::string event : {"missing_field", "extra_field", "missing_collection", "extra_collection", "wrong_scalar", "extra_scalar", "missing_scalar"}) reject(event);
    auto old = owner->handle("empty.increment.alpha"); owner->act("clear_entries"); (void)capture("clear_entries");
    check(!old.send(), "Cleared entry handle still valid"); (void)capture("stale_alpha", true);
    owner->act("reload_entries"); (void)capture("reload_entries"); check(owner->handle("empty.increment.gamma").send(), "Reloaded entry button failed");
    (void)capture("increment_gamma"); owner->act("clear_all"); (void)capture("clear_all"); (void)capture("empty_again");
    auto expired = owner->handle("empty.increment.gamma"); owner.reset();
    check(!expired.send() && wire(initial) == initial_wire, "Schema owner teardown damaged retained frame or handle");
    steps.push_back("{\"event\":\"teardown\",\"status\":\"rejected\",\"handle_rejected\":true,\"retained_frame_preserved\":true}");
    check(sequence == 11 && rejected == 8 && steps.size() == 20, "Explicit schema task incomplete");
    check(d::execution_counters.frontend_calls == (std::string_view(mode) == "cpp-aot" ? 0u : 1u)
       && d::execution_counters.compiled_frames == (std::string_view(mode) == "cpp-aot" ? 11u : 0u)
       && d::execution_counters.interpreted_frames == (std::string_view(mode) == "cpp-aot" ? 0u : 11u), "Explicit schema execution path differs");
    std::cout << "{\"schema_version\":1,\"case_id\":\"p2-dsl-explicit-schema-v1\",\"protocol_sha256\":\"" << GUI_SCHEMA_PROTOCOL_SHA
              << "\",\"source_sha256\":\"" << GUI_SCHEMA_SOURCE_SHA << "\",\"selector\":\"" << GUI_SCHEMA_SELECTOR << "\",\"policy\":\""
              << (d::shared_scopes ? "shared-environment" : "copy-environment") << "\",\"mode\":\"" << mode << "\",\"initially_empty\":true,\"declaration_owned\":true,\"steps\":[";
    for (std::size_t index = 0; index < steps.size(); ++index) { if (index) std::cout << ','; std::cout << steps[index]; }
    std::cout << "],\"execution_counters\":{\"frontend_calls\":" << d::execution_counters.frontend_calls << ",\"interpreted_frames\":"
              << d::execution_counters.interpreted_frames << ",\"compiled_frames\":" << d::execution_counters.compiled_frames << "}}\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
