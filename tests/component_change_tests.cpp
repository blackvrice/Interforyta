#ifdef GUI_COMPONENT_BUILDER
#include "app.hpp"
namespace cb = graphics_ui::cpp_builder;
#else
#include "execution.hpp"
namespace d = graphics_ui::declarative_dsl;
#endif
#include <iostream>
namespace pc = graphics_ui::prototype_contract;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)
const pc::Node& node(const pc::Frame& frame, std::string_view id) {
    auto found = std::find_if(frame.nodes.begin(), frame.nodes.end(), [&](const auto& item) { return item.id == id; });
    if (found == frame.nodes.end()) throw std::runtime_error("missing component change node");
    return *found;
}
int main() try {
#ifdef GUI_COMPONENT_BUILDER
    cb::State<cb::Dashboard> model(cb::Dashboard{});
    auto view = cb::dashboard_view(model);
    auto act = [&](std::string_view action) {
        model.update([&](auto& state) {
            if (action == "loading_to_ready") state.status = "ready";
            else if (action == "connection_error") state.status = "error";
            else if (action == "reverse_cards") std::reverse(state.cards.begin(), state.cards.end());
            else throw std::runtime_error("unknown test action");
        });
    };
    auto capture = [&] { return view.frame("dashboard", 0, "test", 1440, 900); };
#else
    auto view = d::selected::dashboard();
    auto act = [&](std::string_view action) { view.act(std::string(action)); };
    auto capture = [&] { return view.frame(0, "test"); };
#endif
    act("loading_to_ready");
    auto frame = capture();
    CHECK(node(frame, "dashboard.card.latency").text == "Latency = 24");
    act("reverse_cards"); frame = capture();
    CHECK(node(frame, "dashboard.card.latency").bounds.x == 24);
    CHECK(view.handle("dashboard.update-latency").send());
    frame = capture();
    CHECK(node(frame, "dashboard.card.latency").text == "Latency = 42");
    CHECK(node(frame, "dashboard.card.projects").text == "Projects = 12");
    auto stale = view.handle("dashboard.update-latency");
    act("connection_error"); frame = capture();
    CHECK(!stale.send());
    CHECK(view.handle("dashboard.retry").send());
    frame = capture();
    CHECK(node(frame, "dashboard.card.latency").text == "Latency = 42");
    CHECK(!stale.send());
    CHECK(view.handle("dashboard.update-latency").send());
    frame = capture();
    CHECK(node(frame, "dashboard.card.latency").text == "Latency = 42");
    std::cout << "passed: ID-targeted callback after reorder, unmount/remount handle safety, state preserved on recovery\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
