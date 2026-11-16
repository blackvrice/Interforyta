#include "app.hpp"
#include <iostream>
#include <sstream>
namespace h = graphics_ui::hybrid;
namespace pc = graphics_ui::prototype_contract;
void check(bool value, const char* text) { if (!value) throw std::runtime_error(text); }
const pc::Node& node(const pc::Frame& frame, const std::string& id) {
    auto found = std::find_if(frame.nodes.begin(), frame.nodes.end(), [&](const auto& item) { return item.id == id; });
    if (found == frame.nodes.end()) throw std::runtime_error("Missing Hybrid C1 node"); return *found;
}
std::string encode(const pc::Frame& frame) { std::ostringstream out; pc::detail::frame(out, frame); return out.str(); }
std::string read(const std::filesystem::path& path) { std::ifstream input(path, std::ios::binary); return {(std::istreambuf_iterator<char>(input)), {}}; }
std::string replace(std::string source, const std::string& before, const std::string& after) {
    auto at = source.find(before); check(at != std::string::npos, "Missing C1 test mutation anchor"); source.replace(at, before.size(), after); return source;
}
template<class F> void rejects(F operation) { bool caught = false; try { operation(); } catch (const std::exception&) { caught = true; } check(caught, "Expected Hybrid C1 rejection"); }
int main() try {
    check(h::input::component_change, "C1 test was built as baseline");
    auto styles = h::styles(h::default_style_path()); auto view = h::dashboard_view(styles);
    view.mutate([](auto& model) { model.status = "ready"; });
    auto frame = view.frame(0, "ready"); const auto initial_frame = frame; const auto retained = encode(initial_frame);
    check(view.model().cards.size() == 4 && node(frame, "dashboard.card.latency").text == "Latency = 24", "Missing C1 data/component reuse");
    check(node(frame, "dashboard.card.latency").bounds.width == 333 && node(frame, "dashboard.update-latency").bounds.width == 180, "C1 external geometry mismatch");
    auto button = view.handle("dashboard.update-latency");
    rejects([&] { (void)button.send(std::string("projects")); });
    check(encode(view.record_prepared()) == retained && button.send(), "Wrong C1 input changed prepared frame/handle");
    view.frame(1, "updated"); view.mutate([](auto& model) { std::reverse(model.cards.begin(), model.cards.end()); model.width = 800; });
    frame = view.frame(2, "narrow");
    check(node(frame, "dashboard.card.latency").bounds.width == 366 && node(frame, "dashboard.card.latency").text == "Latency = 42", "C1 narrow/reorder lost value");
    const auto before_reload = encode(frame); auto before_handle = view.handle("dashboard.update-latency"); const auto version = styles->revision();
    bool missing_required = false;
    try { styles->reload_file(GUI_HYBRID_DEFAULT_STYLE); } catch (const h::StyleError& error) {
        missing_required = error.code == "E_STYLE_LAYOUT" && error.message == "missing C1 layout.dashboard_update_height";
    }
    check(missing_required && styles->revision() == version && encode(view.record_prepared()) == before_reload, "Baseline style replaced required C1 geometry");
    check(before_handle.send(), "Rejected C1 style invalidated a current handle"); view.frame(3, "still-valid");
    const auto source = read(h::default_style_path()); auto invalid = replace(source, "dashboard_update_width: 180;", "dashboard_update_width: 0;");
    bool range = false;
    try { styles->reload(invalid, "invalid-c1.gstyle"); } catch (const h::StyleError& error) { range = error.code == "E_STYLE_RANGE"; }
    check(range && styles->revision() == version, "Invalid C1 style width was published");
    auto old = view.handle("dashboard.update-latency");
    auto changed = replace(source, "dashboard_update_x: 24;", "dashboard_update_x: 32;");
    changed = replace(changed, "dashboard_update_width: 180;", "dashboard_update_width: 200;");
    styles->reload(changed, "changed-c1.gstyle"); check(!old.send(), "C1 style change accepted stale event");
    rejects([&] { (void)view.record_prepared(); }); frame = view.frame(4, "style");
    check(node(frame, "dashboard.update-latency").bounds.x == 32 && node(frame, "dashboard.update-latency").bounds.width == 200
        && node(frame, "dashboard.card.latency").text == "Latency = 42", "External C1 button geometry/state did not refresh");
    const auto same_revision = styles->revision(); auto same_handle = view.handle("dashboard.update-latency");
    styles->reload(changed + "\n// comment only\n", "same-c1.gstyle");
    check(styles->revision() == same_revision && same_handle.send(), "Same C1 declarations invalidated current callback"); view.frame(5, "same");
    styles->reload(source, "restored-c1.gstyle"); frame = view.frame(6, "restored");
    check(node(frame, "dashboard.update-latency").bounds.x == 24 && node(frame, "dashboard.card.latency").text == "Latency = 42", "C1 restore lost model value");
    // The callback must reject a missing stable ID without changing other records or the prepared snapshot.
    view.mutate([](auto& model) { std::erase_if(model.cards, [](const auto& card) { return card.id == "latency"; }); });
    const auto missing_frame = encode(view.frame(7, "missing-target")); const auto cards_before = view.model().cards.size();
    rejects([&] { (void)view.handle("dashboard.update-latency").send(); });
    check(view.model().cards.size() == cards_before && encode(view.record_prepared()) == missing_frame, "Missing C1 target changed model/frame");
    check(encode(initial_frame) == retained && node(initial_frame, "dashboard.card.latency").text == "Latency = 24", "Initial C1 frame borrowed current model/style");
    std::cout << "Hybrid C1 ID callbacks, narrow layout, external button geometry, required style rollback/reload and preserved state contracts passed\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
