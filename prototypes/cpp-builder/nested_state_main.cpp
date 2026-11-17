#include "nested_state.hpp"
#include <iostream>
#include <sstream>
namespace n = graphics_ui::cpp_builder::nested;
namespace pc = graphics_ui::prototype_contract;
namespace wire = pc::detail;
void path(std::ostream& out, const n::Path& p) {
    wire::array(out, p, [&](const auto& s) {
        out << "{\"type\":"; wire::string(out, s.first); out << ",\"key\":"; wire::string(out, s.second); out << '}';
    });
}
void forest(std::ostream& out, const n::Forest& roots) {
    wire::array(out, roots, [&](const auto& node) {
        out << "{\"type\":"; wire::string(out, node.type); out << ",\"key\":"; wire::string(out, node.key);
        out << ",\"title\":"; wire::string(out, node.title); out << ",\"initial\":" << node.initial
            << ",\"present\":" << (node.present ? "true" : "false") << ",\"visible\":" << (node.visible ? "true" : "false") << ",\"children\":";
        forest(out, node.children); out << '}';
    });
}
void model(std::ostream& out, const n::Model& m) {
    out << "{\"slot\":"; wire::string(out, m.slot); out << ",\"revision\":" << m.revision << ",\"tree\":"; forest(out, m.tree);
    out << ",\"cells\":";
    wire::array(out, n::traversal(m.tree).first, [&](const auto& item) {
        const auto& c = m.cells.at(item.path); out << "{\"path\":"; path(out, item.path);
        out << ",\"count\":" << c.count << ",\"generation\":" << c.generation << ",\"visible\":" << (c.visible ? "true" : "false") << '}';
    });
    out << ",\"created\":" << m.created << ",\"released\":" << m.released << ",\"live\":" << m.cells.size() << '}';
}
std::string bytes(const n::Model& m) { std::ostringstream out; model(out, m); return out.str(); }
std::string bytes(const pc::Frame& f) { std::ostringstream out; wire::frame(out, f); return out.str(); }
void result(std::ostream& out, const n::Result& r) {
    out << "{\"op\":"; wire::string(out, r.op); out << ",\"status\":"; wire::string(out, r.status); out << ",\"journal\":";
    wire::array(out, r.journal, [&](const auto& j) {
        out << "{\"kind\":"; wire::string(out, j.kind); out << ",\"path\":"; path(out, j.path); out << ",\"generation\":" << j.generation;
        if (j.kind == "mount") out << ",\"initial\":" << j.initial;
        out << '}';
    }); out << '}';
}
void snapshot(std::ostream& out, n::Host& host, int sequence, const std::string& event) {
    out << ",\"owners\":";
    wire::array(out, host.owners, [&](const auto& entry) {
        auto encoded = bytes(entry.model()); encoded.pop_back();
        out << encoded << ",\"token\":" << entry.token << ",\"alive\":" << (entry.active ? "true" : "false") << '}';
    });
    out << ",\"slots\":"; wire::array(out, host.slots, [&](const auto& s) {
        out << "{\"slot\":"; wire::string(out, s.name); out << ",\"status\":"; wire::string(out, s.status); out << ",\"token\":";
        if (s.token) out << s.token; else out << "null";
        out << '}';
    });
    out << ",\"frames\":["; bool first = true;
    for (auto& entry : host.owners) if (entry.active) {
        if (!first) out << ','; first = false;
        out << "{\"token\":" << entry.token << ",\"slot\":"; wire::string(out, entry.model().slot); out << ",\"frame\":";
        wire::frame(out, entry.active->frame(sequence, event)); out << '}';
    }
    out << ']';
}
void self_test() {
    const auto initial = nested_input::events().front().actions.front();
    n::Host host; host.perform(initial); auto o = host.owner("main");
    auto retained = o->frame(0, "retained"); const auto old_frame = bytes(retained);
    const n::Path p{{"Panel", "left"}, {"Group", "bucket"}, {"Counter", "alpha"}};
    auto lease = n::Host::capture(o, p); nested_input::Action send; send.payload = "none";
    n::check(host.send(&lease, send) == "sent" && bytes(retained) == old_frame);
    auto rejects = [&](auto operation) {
        const auto before = bytes(o->state.get()); const auto rebuilds = o->view->counters()->rebuilds;
        bool caught = false; try { operation(); } catch (const std::exception&) { caught = true; }
        n::check(caught && bytes(o->state.get()) == before && rebuilds == o->view->counters()->rebuilds);
    };
    auto edit = [&](const std::vector<nested_input::Update>& u) { return n::transaction(o->state, u); };
    nested_input::Update u; u.op = "set_title"; u.path = {{"Panel", "left"}}; u.text = std::string(129, 'x'); rejects([&] { edit({u}); });
    u.op = "set_initial"; u.number = -1; rejects([&] { edit({u}); });
    u.op = "set_type"; u.text = "Unknown"; rejects([&] { edit({u}); });
    u.op = "insert"; u.path.clear(); u.parent.clear(); u.index = 0; u.node = nested_input::initial_tree().front();
    u.node.type = "CounterAlt"; rejects([&] { edit({u}); }); // sibling key uniqueness across types
    u.node.key = "bad\x7f"; rejects([&] { edit({u}); });
    u.node.key = std::string(33, 'x'); rejects([&] { edit({u}); });
    u.node.key = std::string(1, static_cast<char>(0xff)); rejects([&] { edit({u}); });
    u.node.key = "deep"; u.node.children.clear();
    auto* next = &u.node;
    for (int depth = 0; depth < 6; ++depth) {
        next->children.push_back({"Counter", "child", "Child", 0, true, true, {}}); next = &next->children.back();
    }
    rejects([&] { edit({u}); });
    u.node = nested_input::initial_tree().front(); u.node.key = "many"; u.node.children.clear();
    for (int i = 0; i < 64; ++i) u.node.children.push_back({"Counter", "c" + std::to_string(i), "C", 0, true, true, {}});
    rejects([&] { edit({u}); });
    u.op = "move"; u.path = {{"Panel", "left"}, {"Group", "bucket"}, {"Counter", "alpha"}};
    u.parent = {{"Panel", "left"}, {"Group", "bucket"}}; u.index = 1; edit({u});
    n::check(o->state.get().cells.at(p).count == 2 && o->state.get().cells.at(p).generation == 3);
    u.index = 2; rejects([&] { edit({u}); }); // index is checked after source removal
    // Forced failures after staging must preserve generations, counters, props and prepared view.
    o->state.update([](n::Model& m) { m.created = n::limit; });
    u.op = "remount"; u.path = {{"Panel", "left"}}; rejects([&] { edit({u}); });
    o->state.update([](n::Model& m) { m.created = 8; m.revision = n::limit; });
    u.op = "set_title"; u.text = "staged"; rejects([&] { edit({u}); });
    const auto before = bytes(o->state.get()); n::check(host.send(&lease, send) == "rejected-overflow" && bytes(o->state.get()) == before);
    o->state.update([](n::Model& m) { m.revision = 1; });
    n::check(host.send(&lease, send) == "sent");
    auto native = o->view->counters(); std::weak_ptr<n::Owner> weak = o; o.reset();
    nested_input::Action destroy; destroy.op = "destroy"; destroy.owner = "main"; host.perform(destroy);
    n::check(weak.expired() && lease.owner.expired() && native->live == 0 && native->created == native->destroyed);
    send.payload = "bool"; send.boolean = true; n::check(host.send(&lease, send) == "rejected-owner" && bytes(retained) == old_frame);
    // host's saved leases alone must not retain an active owner after host scope exit.
    n::Lease teardown;
    { n::Host temporary; temporary.perform(initial); teardown = n::Host::capture(temporary.owner("main"), p); }
    n::check(teardown.owner.expired());
    std::cout << "Nested Builder rollback/limits/generation/revision overflow, native callback, immutable Frame and weak-owner teardown passed\n";
}
int main(int argc, char** argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--self-test") { self_test(); return 0; }
    n::check(argc == 1); n::Host host; std::vector<std::string> steps; int sequence = 0;
    std::optional<pc::Frame> retained; std::string retained_bytes;
    for (const auto& event : nested_input::events()) {
        std::vector<n::Result> results;
        for (const auto& action : event.actions) {
            std::vector<std::string> before;
            for (const auto& entry : host.owners) before.push_back(bytes(entry.model()));
            const auto prepares = host.execution->prepares, callbacks = host.execution->callbacks;
            auto r = host.perform(action);
            if (r.status.starts_with("rejected-")) {
                n::check(r.journal.empty() && before.size() == host.owners.size());
                for (std::size_t i = 0; i < before.size(); ++i) n::check(before[i] == bytes(host.owners[i].model()));
            }
            if (r.status == "rejected-owner" || r.status == "rejected-stale" || r.status == "rejected-hidden")
                n::check(prepares == host.execution->prepares && callbacks == host.execution->callbacks);
            results.push_back(std::move(r));
        }
        std::ostringstream out; out << "{\"event\":"; wire::string(out, event.event); out << ",\"results\":";
        wire::array(out, results, [&](const auto& r) { result(out, r); }); snapshot(out, host, sequence++, event.event); out << '}'; steps.push_back(out.str());
        // Copy a prepared Frame without an additional prepare or recorded checkpoint.
        if (event.event == "initial") {
            retained = host.owner("main")->view->record_prepared("nested_state", 0, event.event); retained_bytes = bytes(*retained);
        }
        n::check(bytes(*retained) == retained_bytes);
    }
    std::size_t created = 0, destroyed = 0, live = 0, rebuilds = 0;
    for (const auto& entry : host.owners) {
        n::check(!entry.active && entry.witness.expired());
        created += entry.native->created; destroyed += entry.native->destroyed; live += entry.native->live; rebuilds += entry.native->rebuilds;
    }
    n::check(live == 0 && created == destroyed);
    std::cout << "{\"schema_version\":1,\"case_id\":\"p2-nested-state-lifecycle-v1\",\"mode\":\"builder\",\"origin\":\"native-candidate\",\"protocol_sha256\":";
    wire::string(std::cout, nested_input::protocol_sha256); std::cout << ",\"tokens_sha256\":";
    wire::string(std::cout, graphics_ui::cpp_builder::input::fixture_sha256.at("fixtures/tokens.json"));
    std::cout << ",\"steps\":"; wire::array(std::cout, steps, [&](const auto& s) { std::cout << s; });
    const auto& e = *host.execution;
    std::cout << ",\"execution\":{\"prepare_calls\":" << e.prepares << ",\"checkpoint_frames\":" << e.frames << ",\"callback_calls\":" << e.callbacks
        << ",\"successful_callbacks\":" << e.sent << ",\"native_created\":" << created << ",\"native_destroyed\":" << destroyed << ",\"native_live\":" << live
        << ",\"native_rebuilds\":" << rebuilds << ",\"expired_owner_witnesses\":" << host.owners.size() << ",\"retained_frame_unchanged\":true}}\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
