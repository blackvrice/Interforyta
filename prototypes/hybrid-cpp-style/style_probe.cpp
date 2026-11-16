#include "app.hpp"
#include <iostream>
#include <sstream>
namespace h = graphics_ui::hybrid;
namespace pc = graphics_ui::prototype_contract;
void check(bool value, const char* text) { if (!value) throw std::runtime_error(text); }
std::string encode(const pc::Frame& frame) { std::ostringstream out; pc::detail::frame(out, frame); return out.str(); }
template<class View> bool stale_prepared(View& view) {
    try { (void)view.record_prepared(); } catch (const std::logic_error&) { return true; }
    return false;
}
int main(int argc, char** argv) try {
    check(argc == 3 && std::string_view(argv[1]) == "--styles", "usage: hybrid-style-probe --styles directory");
    const auto directory = std::filesystem::absolute(argv[2]); auto style = h::styles(directory / "baseline.gstyle");
    auto settings = h::settings_view(style); auto dashboard = h::dashboard_view(style);
    dashboard.mutate([](auto& model) { model.status = "ready"; });
    std::vector<std::string> steps;
    const auto capture = [&](const std::string& name, const pc::Frame& frame) {
        std::ostringstream out; out << "{\"case\":"; pc::detail::string(out, name);
        out << ",\"status\":\"frame\",\"revision\":" << style->revision() << ",\"frame\":"; pc::detail::frame(out, frame); out << '}'; steps.push_back(out.str());
    };
    const auto retained = settings.frame(0, "initial"); const auto retained_bytes = encode(retained);
    capture("initial_settings", retained); capture("initial_dashboard", dashboard.frame(0, "initial")); int sequence = 1;
    for (const std::string name : {"syntax", "unknown_metric", "duplicate_metric", "missing_metric", "bad_color", "unknown_reference", "range", "version", "layout_bounds", "missing_file"}) {
        auto handle = settings.handle("settings.save"); const auto before = encode(settings.record_prepared()); const auto version = style->revision(); bool rejected = false;
        std::ostringstream row;
        try { style->reload_file(directory / (name + ".gstyle")); } catch (const h::StyleError& error) {
            rejected = true; row << "{\"case\":"; pc::detail::string(row, name); row << ",\"status\":\"rejected\",\"code\":"; pc::detail::string(row, error.code);
            row << ",\"file\":"; pc::detail::string(row, error.file); row << ",\"line\":" << error.at.line << ",\"column\":" << error.at.column << ",\"message\":"; pc::detail::string(row, error.message);
        }
        const bool preserved = encode(settings.record_prepared()) == before && version == style->revision(); const bool accepted = handle.send();
        check(rejected && preserved && accepted, "Failed reload changed last valid view/handle");
        row << ",\"revision\":" << style->revision() << ",\"prepared_preserved\":" << (preserved ? "true" : "false") << ",\"handle_accepted\":" << (accepted ? "true" : "false") << ",\"frame\":";
        pc::detail::frame(row, settings.frame(sequence++, name)); row << '}'; steps.push_back(row.str());
    }
    auto old = settings.handle("settings.save"); style->reload_file(directory / "changed.gstyle");
    const bool stale_change = !old.send(); const bool prepared_refresh = stale_prepared(settings) && stale_prepared(dashboard);
    check(stale_change && prepared_refresh, "Changed style retained stale event/frame");
    capture("changed_settings", settings.frame(sequence++, "changed")); capture("changed_dashboard", dashboard.frame(1, "changed"));
    auto same = settings.handle("settings.save"); const auto version = style->revision(); const auto before = encode(settings.record_prepared());
    style->reload_file(directory / "same.gstyle"); const bool same_preserved = style->revision() == version && encode(settings.record_prepared()) == before;
    check(same_preserved && same.send(), "Equivalent style invalidated current view/event"); capture("same_settings", settings.frame(sequence++, "same"));
    auto changed_handle = settings.handle("settings.save"); style->reload_file(directory / "restored.gstyle"); const bool stale_restore = !changed_handle.send();
    check(stale_restore, "Restored style retained stale event");
    capture("restored_settings", settings.frame(sequence++, "restored")); capture("restored_dashboard", dashboard.frame(2, "restored"));
    const bool retained_ok = encode(retained) == retained_bytes;
    check(retained_ok && settings.frames() + dashboard.frames() == 17, "Hybrid probe retained frame/count mismatch");
    std::cout << "{\"schema_version\":1,\"case_id\":\"p2-hybrid-style-reload-v1\",\"protocol_sha256\":\"" << GUI_HYBRID_RELOAD_SHA << "\",\"steps\":[";
    for (std::size_t index = 0; index < steps.size(); ++index) { if (index) std::cout << ','; std::cout << steps[index]; }
    std::cout << "],\"frames\":" << settings.frames() + dashboard.frames() << ",\"style_revision\":" << style->revision() << ",\"style_load_attempts\":" << style->attempts()
              << ",\"style_load_successes\":" << style->successes() << ",\"stale_after_change_rejected\":" << (stale_change ? "true" : "false")
              << ",\"stale_after_restore_rejected\":" << (stale_restore ? "true" : "false") << ",\"prepared_requires_refresh\":" << (prepared_refresh ? "true" : "false")
              << ",\"same_style_preserved\":" << (same_preserved ? "true" : "false") << ",\"retained_frame_preserved\":" << (retained_ok ? "true" : "false") << "}\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
