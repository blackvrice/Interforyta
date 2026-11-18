#include "lifecycle.hpp"
#include <array>
#include <charconv>
#include <chrono>
#include <iostream>
#include <latch>
#include <span>

namespace graphics_ui::lifecycle_study {
namespace {
namespace json = prototype_contract::detail;
using Clock = std::chrono::steady_clock;
constexpr int warmups = 2, rounds = 5;
#ifdef GUI_LIFECYCLE_COUNTS
constexpr bool counts = true;
#else
constexpr bool counts = false;
#endif

void check(bool pass, std::string_view message) {
    if (!pass) throw std::runtime_error(std::string(message));
}
template<class Act>
void rejects(Act action) {
    try { action(); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Invalid lifecycle operation accepted");
}

Tree card(int id, int initial) {
    return node({{Kind::card, id}, initial, id % 13, true, true, {node({{Kind::text, 0}, 2, 7, true, true, {}})}});
}
Tree fixture(int size) {
    Decl root{{Kind::root, 0}, 0, 0, true, true, {}};
    for (int group = 0; group < 4; ++group) {
        Decl region{{Kind::group, 10 + group}, -group, group, true, true, {}};
        for (int item = 0; item < size / 4; ++item) region.children.push_back(card(100 + group * size / 4 + item, (group * 17 + item) % 53));
        root.children.push_back(node(std::move(region)));
    }
    return node(std::move(root));
}

template<class Edit>
Tree revise(const Tree& tree, std::span<const std::size_t> path, const Edit& action) {
    Decl next = *tree;
    if (path.empty()) action(next);
    else next.children.at(path.front()) = revise(next.children.at(path.front()), path.subspan(1), action);
    return node(std::move(next));
}
template<class Edit>
Tree revise(const Tree& tree, std::initializer_list<std::size_t> path, const Edit& action) {
    return revise(tree, std::span<const std::size_t>(path.begin(), path.size()), action);
}

struct Event { std::string_view name; Tree tree; bool fail{}; };
std::vector<Event> events(int size) {
    const auto init = fixture(size);
    const auto props = revise(init, {0, 1}, [](Decl& item) { item.props += 55; });
    const auto hide = revise(props, {0}, [](Decl& item) { item.visible = false; });
    const auto show = revise(hide, {0}, [](Decl& item) { item.visible = true; });
    const auto insert = revise(show, {1}, [](Decl& item) { item.children.push_back(card(1000, -2)); });
    const auto reverse = revise(insert, {1}, [](Decl& item) { std::reverse(item.children.begin(), item.children.end()); });
    const auto remove = revise(reverse, {1}, [](Decl& item) { item.children.erase(item.children.begin()); });
    const auto reinsert = revise(remove, {1}, [](Decl& item) { item.children.push_back(card(1000, 9)); });
    const auto transferred = reinsert->children[2]->children.front();
    const auto reparent = revise(revise(reinsert, {2}, [](Decl& item) { item.children.erase(item.children.begin()); }),
                                 {3}, [&](Decl& item) { item.children.push_back(transferred); });
    const auto retype = revise(reparent, {0, 0}, [](Decl& item) { item.key.kind = Kind::alternate; });
    const auto presence_off = revise(retype, {2}, [](Decl& item) { item.present = false; });
    const auto presence_on = revise(presence_off, {2}, [](Decl& item) { item.present = true; });
    const auto invalid = revise(presence_on, {1}, [](Decl& item) { item.children.push_back(item.children.front()); });
    const auto retry = revise(presence_on, {0}, [](Decl& item) { item.children.push_back(card(2000, 5)); });
    return {{"initial", init}, {"idle", init}, {"props", props}, {"hide", hide}, {"show", show},
            {"insert", insert}, {"reorder", reverse}, {"remove", remove}, {"reinsert", reinsert},
            {"reparent", reparent}, {"retype", retype}, {"presence_off", presence_off}, {"presence_on", presence_on},
            {"invalid", invalid}, {"rollback", retry, true}, {"retry", retry}, {"clear", {}}};
}

struct Digest {
    std::uint64_t state = 14695981039346656037ull;
    void add(std::uint64_t value) { state = (state ^ value) * 1099511628211ull; }
    std::string hex() const {
        std::string text(16, '0');
        auto n = state;
        for (auto it = text.rbegin(); it != text.rend(); ++it) {
            *it = "0123456789abcdef"[n & 15];
            n >>= 4;
        }
        return text;
    }
};
std::string digest(const Frame& frame) {
    Digest out;
    out.add(frame.revision);
    out.add(frame.subscriptions);
    out.add(frame.cells.size());
    for (const auto& c : frame.cells) {
        out.add(c.path.size());
        for (const auto key : c.path) {
            out.add(static_cast<unsigned>(key.kind));
            out.add(key.id);
        }
        out.add(static_cast<std::uint32_t>(c.initial));
        out.add(static_cast<std::uint32_t>(c.props));
        out.add(static_cast<std::uint32_t>(c.value));
        out.add(static_cast<std::uint32_t>(c.source));
        out.add(c.generation);
        out.add(c.notices);
        out.add(c.visible);
    }
    return out.hex();
}

struct Sample {
    std::string_view name, status;
    Frame frame;
    Work work;
    Changes changes;
    std::array<std::optional<std::int64_t>, 3> ns;
};

template<class Act>
auto measured(std::optional<std::int64_t>& elapsed, Act action) {
    Clock::time_point start;
    if constexpr (!counts) start = Clock::now();
    auto finish = [&] {
        if constexpr (!counts) elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
    };
    try {
        auto output = action();
        finish();
        return output;
    } catch (...) {
        finish();
        throw;
    }
}

std::vector<Sample> run_cycle(Mode mode, const std::vector<Event>& commands) {
    Owner owner(mode);
    std::vector<Sample> result;
    result.reserve(commands.size());
    for (const auto& event : commands) {
        if (event.name == "idle") {
            const auto& initial = commands.front().tree;
            owner.broadcast(9);
            for (int i = 0; i < 3; ++i) {
                const auto& group = initial->children[i];
                const Path target{initial->key, group->key, group->children.front()->key};
                check(owner.add(owner.lease(target), 71 + i), "Cannot seed live card state");
            }
        }
        Sample sample{event.name, "committed", {}, {}, {}, {}};
        try {
            const auto plan = measured(sample.ns[0], [&] { return owner.prepare(event.tree); });
            sample.work = plan.work();
            sample.changes = measured(sample.ns[1], [&] { return owner.commit(plan, event.fail); });
        } catch (const std::invalid_argument&) {
            check(event.name == "invalid", "Valid declaration was rejected");
            sample.status = "invalid";
        } catch (const StagedFailure&) {
            check(event.fail, "Unexpected lifecycle staging failure");
            sample.status = "rollback";
        }
        sample.frame = measured(sample.ns[2], [&] { return owner.frame(); });
        if (sample.status != "committed") check(sample.frame == result.back().frame, "Reject or rollback changed captured frame");
        result.push_back(std::move(sample));
    }
    check(result.back().frame.cells.empty() && result.back().frame.subscriptions == 0, "Clear left active cells or subscriptions");
    return result;
}

void write_cell(const FrameCell& c) {
    auto& out = std::cout;
    out << '[';
    json::array(out, c.path, [&](Key key) { out << '[' << static_cast<unsigned>(key.kind) << ',' << key.id << ']'; });
    out << ',' << c.initial << ',' << c.props << ',' << c.value << ',' << c.source << ',' << c.generation
        << ',' << c.notices << ',' << (c.visible ? "true" : "false") << ']';
}
void write_sample(const Sample& s, bool detailed) {
    auto& out = std::cout;
    out << "{\"event\":";
    json::string(out, s.name);
    out << ",\"status\":";
    json::string(out, s.status);
    out << ",\"revision\":" << s.frame.revision << ",\"subscriptions\":" << s.frame.subscriptions
        << ",\"live\":" << s.frame.cells.size() << ",\"visible\":"
        << std::count_if(s.frame.cells.begin(), s.frame.cells.end(), [](const auto& cell) { return cell.visible; })
        << ",\"mounted\":" << s.changes.mounted << ",\"released\":" << s.changes.released << ",\"frame_hash\":";
    json::string(out, digest(s.frame));
    out << ",\"shape_work\":";
    if constexpr (counts) out << '[' << s.work.visited << ',' << s.work.built << ',' << s.work.reused << ']';
    else out << "null";
    out << ",\"cells\":";
    if (detailed) json::array(out, s.frame.cells, write_cell); else out << "null";
    out << ",\"ns\":";
    if constexpr (counts) out << "null";
    else json::array(out, s.ns, [&](const auto& n) { if (n) out << *n; else out << "null"; });
    out << '}';
}

const Path example{{Kind::root, 0}, {Kind::group, 10}, {Kind::card, 100}};
FrameCell capture_card(const Owner& owner) {
    const auto frame = owner.frame();
    const auto found = std::find_if(frame.cells.begin(), frame.cells.end(), [](const auto& cell) { return cell.path == example; });
    check(found != frame.cells.end(), "Missing mounted test card");
    return *found;
}
std::string_view outcome(Owner::Outcome status) {
    switch (status) {
    case Owner::Outcome::applied: return "applied";
    case Owner::Outcome::stale: return "stale";
    case Owner::Outcome::invalid: return "invalid";
    }
    throw std::logic_error("Unknown effect completion outcome");
}

struct Lifetime {
    std::vector<std::pair<std::string_view, int>> fifo;
    unsigned mounts{}, queue_accepted{}, queue_applied{}, dropped{};
    std::uint64_t old_generation{}, restored_generation{};
    bool worker_stop{}, cross_owner{}, direct_denied{}, hidden_valid{}, injected_preserves{}, removal_stops{},
         old_frame_stable{}, overflow_rejected{}, all_released{}, close_stops{}, expired_sender{}, stage_rejected{},
         stop_observes_commit{}, destructor_releases{};
};

Lifetime lifetime(Mode mode) {
    Lifetime proof{};
    Owner::Lease retained_lease;
    std::optional<Owner::Sender> retained;
    std::optional<Owner::Ticket> retained_ticket;
    const auto base = fixture(8);
    {
        Owner owner(mode), foreign(mode);
        const auto plan = owner.prepare(base);
        proof.mounts = owner.commit(plan).mounted;
        rejects([&] { (void)owner.commit(plan); });
        rejects([&] { (void)foreign.commit(owner.prepare(base)); });
        rejects([&] { (void)owner.prepare(revise(base, {0, 0}, [](Decl& next) { next.initial = 1025; })); });
        foreign.commit(foreign.prepare(base));
        proof.stage_rejected = true;
        const Frame old_frame = owner.frame();
        retained = owner.sender();
        retained_lease = owner.lease(example);
        proof.old_generation = retained_lease.generation();
        owner.broadcast(9);
        check(owner.add(retained_lease, 3) && capture_card(owner).notices == 1, "Initial subscription and local state differ");
        const auto old = owner.start(retained_lease, 0).value();
        std::latch read_stop(1);
        std::jthread watcher([&] { read_stop.wait(); proof.worker_stop = old.stop_token().stop_requested(); });
        const auto ready = owner.start(retained_lease, 0).value();
        read_stop.count_down();
        watcher.join();

        const auto cancelled = owner.start(retained_lease, 1).value();
        check(owner.cancel(cancelled) && cancelled.stop_token().stop_requested() && !owner.cancel(cancelled), "Explicit effect cancellation");
        const auto hidden = owner.start(retained_lease, 2).value();
        const auto removed = owner.start(retained_lease, 3).value();
        proof.cross_owner = foreign.complete(ready, 9) == Owner::Outcome::stale && !foreign.add(retained_lease, 3);
        const auto hidden_tree = revise(base, {0}, [](Decl& next) { next.visible = false; });
        owner.commit(owner.prepare(hidden_tree));
        owner.broadcast(12);
        const auto hide_frame = owner.frame();
        proof.hidden_valid = !capture_card(owner).visible && capture_card(owner).notices == 2 && !hidden.stop_token().stop_requested();
        try { (void)owner.commit(owner.prepare(base), true); } catch (const StagedFailure&) {
            proof.injected_preserves = owner.frame() == hide_frame && !removed.stop_token().stop_requested();
        }
        unsigned accepted{};
        {
            std::jthread worker([&] {
                try { (void)owner.complete(ready, 7); } catch (const std::logic_error&) { proof.direct_denied = true; }
                const std::array<std::pair<Owner::Ticket, int>, 6> jobs{{
                    {old, 9}, {ready, 1025}, {ready, 5}, {ready, 5}, {cancelled, 9}, {hidden, 4},
                }};
                for (const auto& [ticket, delta] : jobs)
                    accepted += retained->post(ticket, delta);
            });
        }
        check(accepted == 6 && capture_card(owner).value == 3, "Worker completed before owner drain");
        owner.drain([&](auto status) { proof.fifo.emplace_back(outcome(status), capture_card(owner).value); });
        check(proof.fifo.size() == 6 && !ready.stop_token().stop_requested(), "Mixed completion FIFO differs");
        check(retained->post(removed, 9), "Cannot queue effect before unmount");
        const auto pruned = revise(hidden_tree, {0}, [](Decl& next) { next.children.erase(next.children.begin()); });
        const std::stop_callback removed_hook(removed.stop_token(), [&] {
            const auto frame = owner.frame();
            proof.stop_observes_commit = frame.cells.size() == old_frame.cells.size() - 2 &&
                frame.subscriptions == frame.cells.size() && !owner.add(retained_lease, 1);
        });
        const auto changes = owner.commit(owner.prepare(pruned));
        check(changes.released == 2 && owner.frame().subscriptions == old_frame.subscriptions - 2, "Unmount leaked subscriptions");
        proof.removal_stops = removed.stop_token().stop_requested() && retained_lease.expired() && !owner.add(retained_lease, 5);
        owner.commit(owner.prepare(base));
        const auto fresh = owner.lease(example);
        proof.restored_generation = fresh.generation();
        owner.drain([&](auto status) { proof.fifo.emplace_back(outcome(status), capture_card(owner).value); });
        owner.broadcast(19);
        const auto current = capture_card(owner);
        check(current.visible && current.value == 0 && current.source == 19 && current.notices == 1 &&
              fresh.generation() > retained_lease.generation(), "Remounted card inherited old state or subscription");
        proof.old_frame_stable = old_frame.cells[2].path == example && old_frame.cells[2].value == 0 &&
            old_frame.cells[2].source == 0 && old_frame.cells[2].notices == 0;

        const auto queued = owner.start(fresh, 0).value();
        {
            std::jthread worker([&] {
                for (int i = 0; i < 32; ++i) proof.queue_accepted += retained->post(queued, 1);
                proof.overflow_rejected = !retained->post(queued, 2);
            });
        }
        unsigned drained{};
        owner.drain([&](auto status) { ++drained; proof.queue_applied += status == Owner::Outcome::applied; });
        check(drained == 32 && proof.queue_applied == 1 && capture_card(owner).value == 1, "Queue capacity or completion idempotence failed");
        retained_ticket = owner.start(fresh, 0).value();
        check(retained->post(*retained_ticket, 2), "Queue did not recover after capacity reached");
        proof.dropped = static_cast<unsigned>(owner.close());
        proof.close_stops = retained_ticket->stop_token().stop_requested() && !retained->post(*retained_ticket, 2);
        proof.all_released = owner.frame().cells.empty() && !owner.frame().subscriptions && fresh.expired();
    }
    proof.expired_sender = !retained->post(*retained_ticket, 2);
    {
        Owner implicit(mode);
        implicit.commit(implicit.prepare(base));
        retained_lease = implicit.lease(example);
        retained_ticket = implicit.start(retained_lease, 0).value();
        retained = implicit.sender();
        check(retained->post(*retained_ticket, 2), "Cannot queue work before implicit destruction");
    }
    proof.destructor_releases = retained_lease.expired() && retained_ticket->stop_token().stop_requested() &&
        !retained->post(*retained_ticket, 2);
    return proof;
}

void write_lifetime(const Lifetime& p) {
    auto& out = std::cout;
    out << "{\"fifo\":";
    json::array(out, p.fifo, [&](const auto& entry) { out << '['; json::string(out, entry.first); out << ',' << entry.second << ']'; });
    out << ",\"mounts\":" << p.mounts << ",\"queue_accepted\":" << p.queue_accepted << ",\"queue_applied\":" << p.queue_applied
        << ",\"dropped\":" << p.dropped << ",\"old_generation\":" << p.old_generation << ",\"restored_generation\":" << p.restored_generation
        << std::boolalpha << ",\"worker_stop\":" << p.worker_stop << ",\"cross_owner\":" << p.cross_owner << ",\"direct_denied\":" << p.direct_denied
        << ",\"hidden_valid\":" << p.hidden_valid << ",\"injected_preserves\":" << p.injected_preserves << ",\"removal_stops\":" << p.removal_stops
        << ",\"old_frame_stable\":" << p.old_frame_stable << ",\"overflow_rejected\":" << p.overflow_rejected << ",\"all_released\":" << p.all_released
        << ",\"close_stops\":" << p.close_stops << ",\"expired_sender\":" << p.expired_sender << ",\"stage_rejected\":" << p.stage_rejected
        << ",\"stop_observes_commit\":" << p.stop_observes_commit << ",\"destructor_releases\":" << p.destructor_releases << '}';
}

int run(std::string_view name, Mode mode, int size) {
    const auto commands = events(size);
    std::vector<std::vector<Sample>> results;
    if constexpr (counts) results.push_back(run_cycle(mode, commands));
    else {
        for (int i = 0; i < warmups; ++i) (void)run_cycle(mode, commands);
        for (int i = 0; i < rounds; ++i) results.push_back(run_cycle(mode, commands));
    }
    auto& out = std::cout;
    out << "{\"schema_version\":1,\"mode\":";
    json::string(out, name);
    out << ",\"size\":" << size << ",\"kind\":\"" << (counts ? "counts" : "timing") << "\",\"warmup_cycles\":"
        << (counts ? 0 : warmups) << ",\"cycles\":";
    json::array(out, results, [&](const auto& cycle) {
        json::array(out, cycle, [&](const auto& sample) { write_sample(sample, counts && size == 32); });
    });
    out << ",\"lifetime\":";
    if constexpr (counts) write_lifetime(lifetime(mode)); else out << "null";
    out << "}\n";
    return out ? 0 : 1;
}
} // namespace
} // namespace graphics_ui::lifecycle_study

int main(int argc, char** argv) try {
    using namespace graphics_ui::lifecycle_study;
    check(argc == 3, "Usage: gui_lifecycle_<kind> <retained|immediate> <32|128|512>");
    const std::string_view name(argv[1]), size_text(argv[2]);
    check(name == "retained" || name == "immediate", "Unknown structure mode");
    int size{};
    const auto parsed = std::from_chars(size_text.data(), size_text.data() + size_text.size(), size);
    check(parsed.ec == std::errc{} && parsed.ptr == size_text.data() + size_text.size() &&
          (size == 32 || size == 128 || size == 512), "Unsupported registered lifecycle size");
    return run(name, name == "retained" ? Mode::retained : Mode::immediate, size);
} catch (const std::exception& error) {
    std::cerr << "Lifecycle study failed: " << error.what() << '\n';
    return 1;
}
