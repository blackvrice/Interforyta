#include "scope_boundary.hpp"
#include "generated_renderers.hpp"
#include <fstream>
#include <iostream>
#include <optional>
namespace d = graphics_ui::declarative_dsl;
namespace pc = graphics_ui::prototype_contract;
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
std::string wire(const pc::Frame& frame) { std::ostringstream stream; pc::detail::frame(stream, frame); return stream.str(); }
template<class F> bool unavailable(F read) {
    try { read(); } catch (const std::logic_error&) { return true; }
    return false;
}
int main() try {
    std::ifstream input(GUI_BOUNDARY_SOURCE_PATH, std::ios::binary); check(input.good(), "Missing boundary source");
    const std::string source((std::istreambuf_iterator<char>(input)), {});
    d::execution_counters = {};
    auto empty = d::boundary_environment(); empty.collections["items"].clear(); bool empty_rejected = false;
    try { (void)d::schema_of(empty); } catch (const std::invalid_argument&) { empty_rejected = true; }
    check(empty_rejected, "Initial empty collection schema contract changed");
#ifdef GUI_DSL_AOT
    auto owner = std::make_unique<d::Session>("scope_boundary.gui", "scope_boundary", d::boundary_environment(), d::boundary_actions(), d::generated::render_scope_boundary);
    constexpr auto mode = "cpp-aot";
#else
    auto owner = std::make_unique<d::Session>(source, "scope_boundary.gui", d::boundary_environment(), d::boundary_actions());
    constexpr auto mode = "ast-interpreter";
#endif
    std::vector<std::string> steps;
    int sequence = 0;
    pc::Frame retained;
    auto frame = [&](const std::string& event, bool rejected = false) {
        auto result = owner->frame(sequence, event); ++sequence;
        steps.push_back("{\"event\":\"" + event + "\",\"status\":\"frame\",\"handle_rejected\":" + (rejected ? "true" : "false") + ",\"frame\":" + wire(result) + '}');
        return result;
    };
    retained = frame("initial"); const auto retained_wire = wire(retained);
    auto old = owner->handle("boundary.increment.alpha.one"); check(old.send(), "Initial bound item click failed");
    (void)frame("increment"); owner->act("reverse"); (void)frame("reverse");
    old = owner->handle("boundary.increment.alpha.one");
    owner->act("empty_items"); (void)frame("empty_items");
    owner->act("refill_items"); (void)frame("refill_items");
    check(!old.send(), "Stale item handle reached replacement collection"); (void)frame("stale_after_refill", true);
    owner->act("empty_groups"); (void)frame("empty_groups");
    owner->act("refill_groups"); (void)frame("refill_groups");
    auto kept = owner->handle("boundary.increment.gamma.three");
    const auto before = owner->environment(); const auto snapshot = wire(owner->record_prepared()); bool aborted = false;
    try { owner->act("abort_action"); } catch (const std::runtime_error& error) { aborted = std::string_view(error.what()) == "boundary action aborted"; }
    check(aborted && owner->environment().values == before.values && owner->environment().collections == before.collections, "Aborted action changed model");
    check(wire(owner->record_prepared()) == snapshot, "Aborted action discarded valid snapshot");
    steps.push_back("{\"event\":\"abort_action\",\"status\":\"rolled-back\",\"snapshot_preserved\":true,\"model_preserved\":true}");
    check(kept.send(), "Aborted action invalidated valid bound handle"); (void)frame("post_abort_click");
    for (const auto& [fault, repair] : {std::pair{"overflow", "repair_overflow"}, {"duplicate", "repair_duplicate"}, {"bad_viewport", "repair_viewport"}}) {
        auto stale = owner->handle("boundary.increment.gamma.three"); owner->act(fault); bool caught = false;
        try { (void)owner->frame(sequence, fault); } catch (const d::Diagnostic& error) {
            caught = true; std::ostringstream step;
            step << "{\"event\":\"" << fault << "\",\"status\":\"error\",\"diagnostic\":{\"file\":\"scope_boundary.gui\",\"code\":";
            pc::detail::string(step, error.code); step << ",\"line\":" << error.location.line << ",\"column\":" << error.location.column << ",\"calls\":[";
            bool first = true;
            for (const auto& call : error.component_calls) {
                if (!first) step << ','; first = false;
                step << "{\"name\":"; pc::detail::string(step, call.name); step << ",\"line\":" << call.at.line << ",\"column\":" << call.at.column << '}';
            }
            step << "]},\"stale_snapshot_rejected\":true,\"handle_rejected\":true,\"retained_frame_preserved\":true}";
            steps.push_back(step.str());
        }
        check(caught && unavailable([&] { (void)owner->record_prepared(); }) && !stale.send() && wire(retained) == retained_wire, "Failed evaluation leaked stale snapshot/handle or damaged owned frame");
        owner->act(repair); (void)frame(repair);
    }
    auto expired = owner->handle("boundary.increment.gamma.three"); owner.reset();
    check(!expired.send() && wire(retained) == retained_wire, "Owner teardown leaked borrowed data");
    steps.push_back("{\"event\":\"teardown\",\"status\":\"rejected\",\"handle_rejected\":true,\"retained_frame_preserved\":true}");
    check(sequence == 12 && steps.size() == 17, "Boundary sequence incomplete");
    check(d::execution_counters.frontend_calls == (std::string_view(mode) == "cpp-aot" ? 0u : 1u)
       && d::execution_counters.compiled_frames == (std::string_view(mode) == "cpp-aot" ? 12u : 0u)
       && d::execution_counters.interpreted_frames == (std::string_view(mode) == "cpp-aot" ? 0u : 12u), "Boundary execution counters differ");
    std::cout << "{\"schema_version\":1,\"case_id\":\"p2-dsl-scope-boundaries-v1\",\"protocol_sha256\":\"" << GUI_BOUNDARY_PROTOCOL_SHA
              << "\",\"source_sha256\":\"" << GUI_BOUNDARY_SOURCE_SHA << "\",\"selector\":\"" << GUI_BOUNDARY_SELECTOR << "\",\"policy\":\""
              << (d::shared_scopes ? "shared-environment" : "copy-environment") << "\",\"mode\":\"" << mode << "\",\"initial_empty_rejected\":true,\"steps\":[";
    for (std::size_t index = 0; index < steps.size(); ++index) { if (index) std::cout << ','; std::cout << steps[index]; }
    std::cout << "],\"execution_counters\":{\"frontend_calls\":" << d::execution_counters.frontend_calls << ",\"interpreted_frames\":"
              << d::execution_counters.interpreted_frames << ",\"compiled_frames\":" << d::execution_counters.compiled_frames << "}}\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
