#include "local_state.hpp"
#include <iostream>
#include <sstream>
#include <tuple>
#ifdef GUI_LOCAL_BUILDER
namespace candidate = graphics_ui::cpp_builder;
#elif defined(GUI_LOCAL_HYBRID)
namespace candidate = graphics_ui::hybrid;
#else
namespace candidate = graphics_ui::declarative_dsl;
#endif
namespace pc = graphics_ui::prototype_contract;
using List = candidate::LocalComponents;
using Handle = decltype(std::declval<List>().handle("", ""));

void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
local_input::Event event_named(const std::string& name) {
    for (const auto& event : local_input::events()) if (event.event == name) return event;
    throw std::invalid_argument("Unknown local test operation");
}
auto snapshot(const List& list) { return std::tuple{list.props(), list.cells(), list.stats()}; }
template<class F> void rejects(List& list, F operation) {
    const auto before = snapshot(list); bool rejected = false;
    try { operation(); } catch (const std::exception&) { rejected = true; }
    require(rejected && snapshot(list) == before, "Rejected local update changed props, cells or generations");
}
std::string frame_bytes(const pc::Frame& frame) { std::ostringstream out; pc::detail::frame(out, frame); return out.str(); }

void self_test() {
    List first, second; first.frame(0, "initial"); second.frame(0, "initial");
    const auto props = first.props(); require(first.handle("left", "alpha").send(), "Local click failed");
    require(first.cells()[0].count == 1 && first.cells()[2].count == 0 && second.cells()[0].count == 0 && first.props() == props,
            "Local state leaked across scope/session or changed domain props");
    first.frame(1, "increment"); auto reset_handle = first.handle("left", "alpha"); const auto other = first.cells()[2];
    first.reset("left", "alpha"); require(!reset_handle.send() && first.cells()[0].count == 0 && first.cells()[2] == other, "Reset did not isolate a fresh generation");
    first.frame(2, "reset"); auto removed = first.handle("left", "beta");
    // Unmount and remount without a render in between must still discard local state.
    first.mutate(event_named("erase_beta")); first.mutate(event_named("insert_beta"));
    require(!removed.send(), "Delete/reinsert between frames revived an old local handle");
    auto retained = first.frame(3, "remounted"); const auto encoded = frame_bytes(retained);
    auto fresh = first.handle("left", "beta");
    rejects(first, [&] { first.mutate(event_named("duplicate_rejected")); });
    rejects(first, [&] { first.reset("left", "absent"); });
    rejects(first, [&] { first.reset("unknown", "beta"); });
    require(frame_bytes(first.view.record_prepared(
#ifdef GUI_LOCAL_BUILDER
                "local_state", 3, "remounted"
#endif
                )) == encoded, "Rejected update invalidated the previous prepared frame");
    require(fresh.send(), "Rejected update invalidated a still-current handle");
    first.frame(4, "increment"); rejects(first, [&] { (void)first.handle("left", "beta").send(true); });
    require(frame_bytes(retained) == encoded, "Old frame borrowed local state storage");
    List empty(std::vector<local_input::Prop>{}); require(empty.cells().empty(), "Empty local owner allocated cells");
    empty.mutate(event_named("insert_alpha")); empty.frame(0, "insert"); require(empty.handle("right", "alpha").send(), "Initially empty owner failed");
    empty.frame(1, "updated"); auto moved_handle = empty.handle("left", "alpha"); List moved = std::move(empty);
    require(moved_handle.send(), "Moving the local owner broke a current handle");
    bool moved_rejected = false;
    try { (void)empty.cells(); } catch (const std::logic_error&) { moved_rejected = true; }
    require(moved_rejected, "Moved-from local owner was accessible");
    moved.frame(2, "moved"); auto teardown = moved.handle("left", "alpha");
    { List temporary; temporary.frame(0, "temporary"); teardown = temporary.handle("left", "alpha"); }
    require(!teardown.send(), "Local handle kept a destroyed owner alive");
    bool duplicate = false, invalid_key = false;
    try { List bad({{"alpha", "A"}, {"alpha", "B"}}); } catch (const std::exception&) { duplicate = true; }
    try { List bad({{"a:b", "A"}}); } catch (const std::exception&) { invalid_key = true; }
    require(duplicate && invalid_key, "Invalid initial local identities accepted");
    std::cout << "Local scope/session isolation, reset, between-frame unmount, rollback, typed input, empty owner and lifetime contracts passed\n";
}

int main(int argc, char** argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--self-test") { self_test(); return 0; }
    require(argc == 1, "Local candidate takes no expected recording input");
#if !defined(GUI_LOCAL_BUILDER) && !defined(GUI_LOCAL_HYBRID)
    candidate::execution_counters = {};
#endif
    std::map<std::string, Handle> saved; std::vector<std::string> steps; std::vector<pc::Frame> frames;
    std::int64_t live_after_clear = -1; int stale = 0, invalid = 0;
#ifdef GUI_LOCAL_HYBRID
    std::uint64_t native_frames{}, style_revision{}, style_attempts{}, style_successes{};
#endif
    {
        List list; int sequence = 0;
        for (const auto& event : local_input::events()) {
            std::string status = "frame";
            if (event.op == "click") require(list.handle(event.scope, event.key).send(), "Fresh local event rejected");
            else if (event.op == "reject_saved") {
                const auto before = snapshot(list); require(!saved.at(event.saved).send() && snapshot(list) == before, "Old local handle reached reset/remounted state");
                ++stale; status = "rejected-handle";
            } else if (event.op == "reject_duplicate" || event.op == "reject_missing") {
                rejects(list, [&] { list.mutate(event); }); ++invalid; status = "rejected-update";
            } else if (event.op != "none") list.mutate(event);
            auto frame = list.frame(sequence++, event.event); std::ostringstream out;
            out << "{\"event\":"; pc::detail::string(out, event.event); out << ",\"status\":"; pc::detail::string(out, status);
            out << ",\"props\":"; pc::detail::array(out, list.props(), [&](const auto& prop) {
                out << "{\"id\":"; pc::detail::string(out, prop.id); out << ",\"title\":"; pc::detail::string(out, prop.title); out << '}';
            });
            out << ",\"instances\":"; pc::detail::array(out, list.cells(), [&](const auto& cell) {
                out << "{\"scope\":"; pc::detail::string(out, cell.scope); out << ",\"key\":"; pc::detail::string(out, cell.key);
                out << ",\"count\":" << cell.count << ",\"generation\":" << cell.generation << '}';
            });
            const auto stats = list.stats(); out << ",\"created\":" << stats[0] << ",\"released\":" << stats[1] << ",\"live\":" << stats[2] << ",\"frame\":";
            pc::detail::frame(out, frame); out << '}'; steps.push_back(out.str()); frames.push_back(std::move(frame));
            if (event.event == "initial") {
                saved.emplace("reset", list.handle("left", "alpha")); saved.emplace("removed", list.handle("left", "beta"));
            }
            if (event.event == "increment_reset_alpha") saved.emplace("cleared", list.handle("left", "alpha"));
        }
        const auto stats = list.stats(); require(stats[0] == 9 && stats[1] == 9 && stats[2] == 0, "Local cells leaked after clear"); live_after_clear = stats[2];
#ifdef GUI_LOCAL_HYBRID
        native_frames = list.view.frames(); style_revision = list.style().revision(); style_attempts = list.style().attempts(); style_successes = list.style().successes();
        require(native_frames == 21 && style_revision == 1 && style_attempts == 1 && style_successes == 1,"Hybrid local frame/style path differs");
#endif
    }
    bool teardown = true;
    for (const auto& [name, handle] : saved) { (void)name; teardown = !handle.send() && teardown; }
    const bool retained = frames[3].nodes[1].text == "Alpha: 2";
    require(stale == 4 && invalid == 2 && teardown && retained && steps.size() == 21, "Local state scenario incomplete");
    std::cout << "{\"schema_version\":1,\"case_id\":\"p2-component-local-state-v1\",\"protocol_sha256\":";
    pc::detail::string(std::cout, local_input::protocol_sha256); std::cout << ",\"mode\":\"" << GUI_LOCAL_MODE << "\",\"policy\":\"";
#ifdef GUI_LOCAL_BUILDER
    std::cout << "retained";
#elif defined(GUI_LOCAL_HYBRID)
    std::cout << "snapshot-style";
#else
    std::cout << (candidate::shared_scopes ? "shared-environment" : "copy-environment");
#endif
    std::cout << "\",\"steps\":[";
    for (std::size_t index = 0; index < steps.size(); ++index) { if (index) std::cout << ','; std::cout << steps[index]; }
    std::cout << "]";
#ifdef GUI_LOCAL_BUILDER
    std::cout << ",\"frontend_calls\":0,\"interpreted_frames\":0,\"compiled_frames\":0";
#elif defined(GUI_LOCAL_HYBRID)
    std::cout << ",\"frontend_calls\":0,\"interpreted_frames\":0,\"compiled_frames\":0,\"native_frames\":" << native_frames
              << ",\"style_revision\":" << style_revision << ",\"style_load_attempts\":" << style_attempts << ",\"style_load_successes\":" << style_successes;
#else
    std::cout << ",\"frontend_calls\":" << candidate::execution_counters.frontend_calls << ",\"interpreted_frames\":" << candidate::execution_counters.interpreted_frames
              << ",\"compiled_frames\":" << candidate::execution_counters.compiled_frames;
#endif
    std::cout << ",\"stale_rejections\":" << stale << ",\"invalid_updates\":" << invalid << ",\"teardown_rejected\":true,\"retained_frame_preserved\":true,\"local_live_after_clear\":" << live_after_clear << "}\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
