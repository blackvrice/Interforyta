#include "app.hpp"
#include <iostream>
#include <type_traits>

namespace cb = graphics_ui::cpp_builder;
namespace pc = graphics_ui::prototype_contract;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)
template<class Exception = std::invalid_argument, class F> void rejects(F fn) {
    bool threw = false;
    try { fn(); } catch (const Exception&) { threw = true; }
    CHECK(threw);
}
pc::Frame settings_frame(cb::View& view) { return view.frame("settings", 0, "test", 1000, 700); }
const pc::Node& node(const pc::Frame& frame, const std::string& id) {
    const auto found = std::find_if(frame.nodes.begin(), frame.nodes.end(), [&](const auto& node) { return node.id == id; });
    if (found == frame.nodes.end()) throw std::runtime_error("Test node missing: " + id);
    return *found;
}
void state_ownership() {
    cb::State<int> state(1);
    auto copied = state;
    copied.set(2); CHECK(state.get() == 2);
    auto moved = std::move(copied);
    moved.set(3); CHECK(state.get() == 3);
    rejects<std::logic_error>([&] { (void)copied.get(); });
    rejects<std::runtime_error>([&] { state.update([](int& value) { const auto old = value; value = 4; if (old == 3) throw std::runtime_error("edit"); }); });
    CHECK(state.get() == 3);
}
void subscriptions() {
    cb::State<int> state(0);
    int first = 0, second = 0;
    cb::Subscription one, two;
    one = state.subscribe([&] { ++first; one.reset(); two.reset(); });
    two = state.subscribe([&] { ++second; });
    state.set(1); CHECK(first == 1 && second == 0 && state.subscribers() == 0);
    auto throwing = state.subscribe([] { throw std::runtime_error("listener"); });
    auto remaining = state.subscribe([&] { ++second; });
    rejects<std::runtime_error>([&] { state.set(2); });
    CHECK(second == 1 && state.get() == 2);
    cb::Subscription survives;
    { cb::State<int> temporary(0); survives = temporary.subscribe([] {}); }
    survives.reset();
    auto moved = std::move(remaining);
    CHECK(state.subscribers() == 2);
    moved.reset(); CHECK(state.subscribers() == 1);
}
void settings_inputs() {
    cb::State<cb::Settings> model(cb::Settings{});
    auto view = cb::settings_view(model);
    auto initial = settings_frame(view);
    CHECK(view.handle("settings.volume").send(std::int64_t(75)));
    CHECK(model.get().volume == 75);
    rejects([&] { view.handle("settings.volume").send(true); });
    rejects([&] { view.handle("settings.volume").send(std::int64_t(101)); });
    CHECK(model.get().volume == 75);
    CHECK(view.handle("settings.username").send(std::string{}));
    CHECK(!view.handle("settings.save").send() && model.get().saves == 0);
    CHECK(view.generation("settings.validation").has_value());
    CHECK(view.handle("settings.username").send(std::string(33, 'a')));
    CHECK(!view.handle("settings.save").send());
    CHECK(view.handle("settings.username").send(std::string("홍길동")));
    CHECK(view.handle("settings.save").send() && model.get().saves == 1);
    rejects([&] { view.handle("settings.username").send(std::string("\xed\xa0\x80")); });
    rejects([&] { view.handle("settings.language").send(std::string("unknown")); });
    auto frame = settings_frame(view);
    CHECK(!view.generation("settings.validation"));
    CHECK(std::get<std::string>(node(frame, "settings.username").value) == "홍길동");
    CHECK(std::get<std::int64_t>(node(initial, "settings.volume").value) == 50);
}
void view_move_and_cleanup() {
    static_assert(!std::is_copy_constructible_v<cb::View> && std::is_nothrow_move_constructible_v<cb::View>);
    cb::State<cb::Settings> model(cb::Settings{});
    std::optional<cb::View::Handle> handle;
    std::shared_ptr<const cb::Counters> counters;
    {
        auto view = cb::settings_view(model);
        (void)settings_frame(view);
        counters = view.counters(); handle = view.handle("settings.volume");
        auto moved = std::move(view);
        rejects<std::logic_error>([&] { (void)settings_frame(view); });
        CHECK(handle->send(std::int64_t(60)) && model.get().volume == 60 && model.subscribers() == 1);
        (void)settings_frame(moved);
    }
    CHECK(model.subscribers() == 0 && !handle->send(std::int64_t(70)));
    CHECK(counters->live == 0 && counters->created == counters->destroyed);
}
void move_assignment() {
    cb::State<cb::Settings> first(cb::Settings{}), second(cb::Settings{});
    auto one = cb::settings_view(first), two = cb::settings_view(second);
    (void)settings_frame(one); (void)settings_frame(two);
    auto obsolete = one.handle("settings.volume"), kept = two.handle("settings.volume");
    one = std::move(two);
    CHECK(first.subscribers() == 0 && second.subscribers() == 1);
    CHECK(!obsolete.send(std::int64_t(2)));
    CHECK(kept.send(std::int64_t(80)) && second.get().volume == 80 && first.get().volume == 50);
}
void stable_identity() {
    cb::State<cb::Dashboard> model(cb::Dashboard{});
    model.update([](auto& value) { value.status = "ready"; });
    auto view = cb::dashboard_view(model);
    (void)view.frame("dashboard", 0, "test", 1440, 900);
    auto generation = view.generation("dashboard.card.projects");
    auto counters = view.counters();
    auto created = counters->created, rebuilds = counters->rebuilds;
    (void)view.frame("dashboard", 1, "unchanged", 1440, 900);
    CHECK(counters->rebuilds == rebuilds);
    model.update([](auto& value) { std::reverse(value.cards.begin(), value.cards.end()); value.cards.back().value = 99; });
    auto frame = view.frame("dashboard", 2, "reorder", 1440, 900);
    CHECK(view.generation("dashboard.card.projects") == generation && counters->created == created);
    CHECK(frame.nodes.back().id == "dashboard.card.projects" && std::get<std::int64_t>(frame.nodes.back().value) == 99);
    model.update([](auto& value) { value.width = 800; value.dark = false; });
    frame = view.frame("dashboard", 3, "resize", 800, 900);
    CHECK(frame.nodes.back().bounds.y == 292 && frame.nodes.back().bounds.width == 752);
    CHECK(frame.paint[0].color == "#f3f6fb" && view.generation("dashboard.card.projects") == generation);
}
void removed_handles() {
    cb::State<cb::Dashboard> model(cb::Dashboard{});
    auto view = cb::dashboard_view(model);
    model.update([](auto& value) { value.status = "error"; });
    (void)view.frame("dashboard", 0, "error", 1440, 900);
    auto old = view.handle("dashboard.retry");
    auto generation = view.generation("dashboard.retry");
    CHECK(old.send() && model.get().status == "ready");
    CHECK(!old.send());
    auto cards = view.generation("dashboard.card.projects");
    model.update([](auto& value) { value.status = "error"; });
    CHECK(!old.send()); // Refresh before dispatch sees a different mount of the same ID.
    CHECK(view.generation("dashboard.retry") != generation);
    CHECK(view.handle("dashboard.retry").send());
    CHECK(view.generation("dashboard.card.projects") != cards);
}
void invalid_descriptions() {
    cb::State<int> mode(0);
    cb::View view([mode] {
        auto root = cb::element("root", "canvas");
        root.add(cb::element("child", mode.get() == 3 ? "button" : "label").at(0, 0, mode.get() == 2 ? 0 : 100, 20));
        if (mode.get() == 1) root.add(cb::element("child", "label"));
        return cb::Tree{std::move(root), cb::theme(true)};
    });
    view.watch(mode);
    (void)view.frame("test", 0, "initial", 300, 300);
    auto generation = view.generation("child");
    auto counters = view.counters(); const auto created = counters->created;
    for (int invalid : {1, 2, 3}) {
        mode.set(invalid);
        rejects([&] { (void)view.frame("test", 0, "invalid", 300, 300); });
        CHECK(counters->created == created && counters->live == 2);
        mode.set(0); (void)view.frame("test", 0, "restored", 300, 300);
        CHECK(view.generation("child") == generation);
    }
    rejects([&] { (void)view.frame("test", 0, "bad size", 0, 300); });
    rejects([&] { (void)cb::Layout{cb::Layout::Kind::grid, 0, 0, 0, 20, 0, 0, 1}.resolve({0, 0, 100, 100}); });
}
void nested_layout() {
    cb::View view([] {
        return cb::Tree{cb::element("root", "canvas").add(cb::element("panel", "panel").at(10, 20, 200, 100)
            .add(cb::element("child", "label").label("Nested").stretch(5, 7, 32))), cb::theme(true)};
    });
    auto frame = view.frame("test", 0, "initial", 300, 300);
    const auto bounds = node(frame, "child").bounds;
    CHECK(bounds.x == 15 && bounds.y == 27 && bounds.width == 190 && bounds.height == 32);
    CHECK(frame.paint.size() == 4 && frame.paint[2].node == "child" && frame.paint[3].op == "text");
}
void prepared_recording() {
    cb::State<cb::Settings> model(cb::Settings{}); auto view = cb::settings_view(model);
    rejects<std::logic_error>([&] { (void)view.record_prepared("settings", 0, "initial"); });
    view.prepare(1280, 800); auto copy = view.record_prepared("settings", 0, "initial");
    copy.nodes.clear(); CHECK(!view.record_prepared("settings", 0, "initial").nodes.empty());
    const auto rebuilds = view.counters()->rebuilds; view.prepare(1280, 800); CHECK(view.counters()->rebuilds == rebuilds);
    CHECK(view.handle("settings.volume").send(std::int64_t(65)));
    rejects<std::logic_error>([&] { (void)view.record_prepared("settings", 1, "changed"); });
    view.prepare(1280, 800); CHECK(std::get<std::int64_t>(node(view.record_prepared("settings", 1, "changed"), "settings.volume").value) == 65);
}
int main() try {
    for (auto [name, run] : {std::pair{"state ownership", state_ownership}, {"subscription cleanup/exception", subscriptions},
             {"typed Settings inputs", settings_inputs}, {"View move/cleanup", view_move_and_cleanup},
             {"View move assignment", move_assignment}, {"stable ID/reorder/resize", stable_identity},
             {"unmount/remount handles", removed_handles}, {"invalid descriptions/recovery", invalid_descriptions},
             {"nested layout/painter order", nested_layout}, {"prepared recording/stale model/copy", prepared_recording}}) {
        run(); std::cout << "passed: " << name << '\n';
    }
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
