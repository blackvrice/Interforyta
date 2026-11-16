#include "empty_schema.hpp"
#include "generated_renderers.hpp"
#include <iostream>

namespace d = graphics_ui::declarative_dsl;
namespace pc = graphics_ui::prototype_contract;

template<class Map> void types(std::ostream& out, const Map& values) {
    out << '{'; bool comma = false;
    for (const auto& [name, type] : values) {
        if (comma) out << ',';
        comma = true; pc::detail::string(out, name); out << ':'; pc::detail::string(out, d::type_name(type));
    }
    out << '}';
}

int main() try {
    const auto view = d::generated::compiled_empty_schema();
    d::execution_counters = {};
    auto session = std::make_unique<d::Session>(view, d::empty_schema_environment(), d::empty_schema_declaration(), d::empty_schema_actions());
    std::vector<pc::Frame> frames{session->frame(0, "initial")};
    session->act("load_entries"); frames.push_back(session->frame(1, "load_entries"));
    auto handle = session->handle("empty.increment.alpha");
    if (!handle.send()) throw std::runtime_error("Regenerated action rejected its authored argument");
    frames.push_back(session->frame(2, "increment_alpha")); session.reset();
    const bool teardown_rejected = !handle.send();
    std::cout << "{\"schema_version\":1,\"case_id\":\"p2-dsl-aot-regeneration-v1\",\"protocol_sha256\":\"" << GUI_AOT_REGENERATION_PROTOCOL_SHA
              << "\",\"policy\":\"" << (d::shared_scopes ? "shared-environment" : "copy-environment") << "\",\"metadata\":{\"version\":" << view.version()
              << ",\"file\":"; pc::detail::string(std::cout, view.file());
    std::cout << ",\"workload\":"; pc::detail::string(std::cout, view.workload());
    std::cout << ",\"values\":"; types(std::cout, view.schema().values);
    std::cout << ",\"collections\":{"; bool comma = false;
    for (const auto& [name, fields] : view.schema().collections) {
        if (comma) std::cout << ',';
        comma = true; pc::detail::string(std::cout, name); std::cout << ':'; types(std::cout, fields);
    }
    std::cout << "},\"actions\":"; types(std::cout, view.action_arguments());
    std::cout << "},\"frames\":";
    pc::detail::array(std::cout, frames, [&](const auto& frame) { pc::detail::frame(std::cout, frame); });
    std::cout << ",\"frontend_calls\":" << d::execution_counters.frontend_calls << ",\"compiled_frames\":" << d::execution_counters.compiled_frames
              << ",\"interpreted_frames\":" << d::execution_counters.interpreted_frames
              << ",\"teardown_handle_rejected\":" << (teardown_rejected ? "true" : "false") << "}\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
