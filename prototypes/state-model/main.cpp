#include "model.hpp"
#include <charconv>
#include <chrono>
#include <iostream>
#include <latch>

namespace graphics_ui::state_study {
namespace {
namespace json = prototype_contract::detail;
using Clock = std::chrono::steady_clock;
constexpr int warmup = 2, rounds = 5;
#ifdef GUI_STATE_MODEL_COUNTS
constexpr bool counted = true;
#else
constexpr bool counted = false;
#endif

void check(bool accepted, std::string_view reason) {
    if (!accepted) throw std::runtime_error(std::string(reason));
}

std::string_view status_name(Status value) {
    switch (value) {
    case Status::changed: return "changed";
    case Status::unchanged: return "unchanged";
    case Status::invalid: return "invalid";
    case Status::stale: return "stale";
    }
    throw std::logic_error("Unknown state receipt status");
}

struct Digest {
    std::uint64_t hash = 14695981039346656037ull;
    void add(int value) { hash = (hash ^ static_cast<std::uint32_t>(value)) * 1099511628211ull; }
    std::string string() const {
        std::string result(16, '0');
        auto value = hash;
        for (auto it = result.rbegin(); it != result.rend(); ++it) {
            *it = "0123456789abcdef"[value & 15];
            value >>= 4;
        }
        return result;
    }
};

void write_notices(std::ostream& out, const std::vector<Notice>& notices) {
    json::array(out, notices, [&](const Notice& notice) {
        out << '[' << notice.row << ',' << notice.slot << ',' << notice.value << ']';
    });
}

struct EventRecord {
    std::string_view name;
    Status status;
    std::string values, notice_hash;
    std::size_t notice_count;
    Connections connections;
    std::optional<std::vector<Notice>> notices;
    std::optional<Metrics> counts;
    std::optional<std::int64_t> elapsed;
};

void write_event(const EventRecord& item) {
    auto& out = std::cout;
    out << "{\"event\":";
    json::string(out, item.name);
    out << ",\"status\":";
    json::string(out, status_name(item.status));
    out << ",\"values\":";
    json::string(out, item.values);
    out << ",\"notice_hash\":";
    json::string(out, item.notice_hash);
    out << ",\"notice_count\":" << item.notice_count << ",\"connections\":[" << item.connections.inputs << ','
        << item.connections.outputs << "],\"notices\":";
    if (item.notices) write_notices(out, *item.notices); else out << "null";
    out << ",\"counts\":";
    if (item.counts) {
        const auto& counts = *item.counts;
        out << '[' << counts.invalidations << ',' << counts.evaluations << ',' << counts.slot_calls << ',' << counts.notifications << ']';
    } else out << "null";
    out << ",\"elapsed_ns\":";
    if (item.elapsed) out << *item.elapsed; else out << "null";
    out << '}';
}

template<class Engine>
class Cycle {
    Model<Engine> model_;
    int size_;
    bool record_;
    std::vector<EventRecord> log_;

    template<class Act>
    void event(std::string_view name, Act action) {
        model_.begin();
        Clock::time_point start;
        if constexpr (!counted) start = Clock::now();
        const auto status = action();
        std::optional<std::int64_t> elapsed;
        if constexpr (!counted) elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
        if (!record_) return;
        const auto& notices = model_.sink().pending();
        const auto connections = model_.connections();
        Digest value_hash, notice_hash;
        for (const auto value : model_.values()) value_hash.add(value);
        for (const auto& notice : notices) {
            notice_hash.add(notice.row);
            notice_hash.add(notice.slot);
            notice_hash.add(notice.value);
        }
        EventRecord item{name, status, value_hash.string(), notice_hash.string(), notices.size(), connections, {}, {}, elapsed};
#ifdef GUI_STATE_MODEL_COUNTS
        if (size_ == 32) item.notices = notices;
        item.counts = model_.sink().metrics();
#endif
        log_.push_back(std::move(item));
    }

    void change(std::string_view name, std::initializer_list<Edit> edits) {
        const Action command{std::vector<Edit>(edits), {}};
        event(name, [&] { return model_.commit(command); });
    }

public:
    Cycle(int size, bool record) : model_(size), size_(size), record_(record) {
        if (record_) log_.reserve(15);
    }
    std::vector<EventRecord> run() {
        event("mount", [&] {
            for (int row = 0; row < size_; ++row) model_.mount(row);
            return Status::changed;
        });
        change("inactive", {{second, 23}});
        change("local", {{local + 1, 9}});
        change("active", {{first, 14}});
        change("gate", {{selector, 1}, {second, 19}, {second, 21}, {first, 31}, {local + 1, -2}, {local + 1, 7}});
        change("old_branch", {{first, 45}});
        change("equal_result", {{second, 23}, {local + 1, 6}});
        change("noop", {{local + 1, 8}, {local + 1, 6}});
        change("reject", {{second, 44}, {-1, 0}});
        event("unmount", [&] { model_.unmount(1); return Status::changed; });
        change("detached", {{local + 1, -4}});
        event("remount", [&] {
            check(model_.mount(1).generation == 2, "Remount needs a fresh generation");
            return Status::changed;
        });
        change("swap_branch", {{selector, 0}});
        event("bulk_release", [&] {
            for (int row = 0; row < size_; ++row) model_.unmount(row);
            return Status::changed;
        });
        change("unowned_update", {{first, 7}});
        check(model_.connections().inputs == 0 && model_.connections().outputs == 0, "Study left live connections");
        return std::move(log_);
    }
};

struct Delivery { Status status; std::vector<Notice> notices; };
struct AsyncProof {
    std::vector<Delivery> deliveries;
    Values final_values;
    unsigned queued{}, drained{}, changed{}, dropped{};
    bool owner_guard{}, overflow_rejected{}, after_close_rejected{}, after_destroy_rejected{}, fifo_isolated{};
    bool foreign_rejected{}, close_releases_links{}, posts_during_drain_deferred{};
};

template<class Engine>
bool deferred_post() {
    Model<Engine> model(4);
    const auto sender = model.sender();
    check(sender.post({{{first, 5}}, {}}), "Cannot queue initial update for concurrent drain");
    std::latch received(1), posted(1);
    bool accepted = false;
    std::jthread worker([&] {
        received.wait();
        accepted = sender.post({{{first, 6}}, {}});
        posted.count_down();
    });
    int first_batch{}, second_batch{};
    model.drain([&](Status status, const auto&) {
        ++first_batch;
        if (first_batch == 1) {
            received.count_down();
            posted.wait();
        }
        check(status == Status::changed && model.values()[first] == 5, "Concurrent post leaked into captured batch");
    });
    if (!first_batch) received.count_down();
    worker.join();
    model.drain([&](Status status, const auto&) {
        ++second_batch;
        check(status == Status::changed && model.values()[first] == 6, "Deferred post lost its update");
    });
    return accepted && first_batch == 1 && second_batch == 1;
}

template<class Engine>
AsyncProof async_proof() {
    AsyncProof result{};
    std::optional<Sender> retained;
    {
        Model<Engine> model(4);
        retained = model.sender();
        model.mount(0);
        const auto old = model.mount(1);
        {
            Model<Engine> foreign(4);
            const auto other = foreign.mount(1);
            result.foreign_rejected = model.commit({{{local + 1, 8}}, other}) == Status::stale;
            check(result.foreign_rejected, "Target token crossed state owners");
        }
        const auto before = model.values();
        unsigned first_posts{};
        {
            std::jthread worker([&] {
                try { (void)model.commit({{{first, 33}}, {}}); }
                catch (const std::logic_error&) { result.owner_guard = true; }
                first_posts += retained->post({{{local + 1, 8}}, old});
                first_posts += retained->post({{{second, 27}}, {}});
                first_posts += retained->post({{{first, 10}}, {}});
                first_posts += retained->post({{{second, 33}, {first, 2000}}, {}});
            });
        }
        result.fifo_isolated = model.values() == before;
        check(first_posts == 4 && result.owner_guard && result.fifo_isolated, "Worker failed to enqueue isolated updates");
        model.unmount(1);
        const auto fresh = model.mount(1);
        check(old.generation != fresh.generation, "Reused binding has the same generation");
        {
            std::jthread worker([&] {
                first_posts += retained->post({{{local + 1, 9}}, fresh});
                first_posts += retained->post({{{first, 22}}, fresh});
                first_posts += retained->post({{{first, 6}, {selector, 1}}, {}});
            });
        }
        check(first_posts == 7, "Worker did not queue subsequent updates");
        model.drain([&](Status status, const std::vector<Notice>& notices) { result.deliveries.push_back({status, notices}); });
        check(result.deliveries.size() == 7, "Lost queued work during drain");
        model.drain([](Status, const auto&) { throw std::runtime_error("Queue not empty after drain"); });

        {
            std::jthread worker([&] {
                for (int i = 0; i < queue_limit; ++i) result.queued += retained->post({{{first, 12}}, {}});
                result.overflow_rejected = !retained->post({{{first, 100}}, {}});
            });
        }
        model.drain([&](Status status, const auto& notices) {
            ++result.drained;
            if (status == Status::changed) ++result.changed;
            check(notices.empty(), "Inactive queued update notified a live binding");
        });
        check(result.queued == queue_limit && result.drained == queue_limit && result.changed == 1 && result.overflow_rejected,
              "Bounded inbox overflow, dedup or recovery failed");
        result.final_values = model.values();
        check(retained->post({{{second, 31}}, {}}), "Queue did not recover after overflow");
        result.dropped = static_cast<unsigned>(model.close());
        result.close_releases_links = !model.connections().inputs && !model.connections().outputs;
        result.after_close_rejected = !retained->post({{{first, 7}}, {}});
        check(result.dropped == 1 && result.after_close_rejected && result.close_releases_links && model.values() == result.final_values,
              "Close did not discard queued work and release subscriptions");
    }
    result.after_destroy_rejected = !retained->post({{{first, 7}}, {}});
    check(result.after_destroy_rejected, "Expired sender kept an owner alive");
    result.posts_during_drain_deferred = deferred_post<Engine>();
    check(result.posts_during_drain_deferred, "Work posted while draining must be retained for the next drain");
    return result;
}

void write_async(const AsyncProof& result) {
    auto& out = std::cout;
    out << "{\"deliveries\":";
    json::array(out, result.deliveries, [&](const Delivery& item) {
        out << "{\"status\":";
        json::string(out, status_name(item.status));
        out << ",\"notices\":";
        write_notices(out, item.notices);
        out << '}';
    });
    out << ",\"final_values\":";
    json::array(out, result.final_values, [&](int value) { out << value; });
    out << ",\"queued\":" << result.queued << ",\"drained\":" << result.drained << ",\"changed\":" << result.changed
        << ",\"dropped_on_close\":" << result.dropped << std::boolalpha << ",\"owner_guard\":" << result.owner_guard
        << ",\"overflow_rejected\":" << result.overflow_rejected << ",\"after_close_rejected\":" << result.after_close_rejected
        << ",\"after_destroy_rejected\":" << result.after_destroy_rejected << ",\"fifo_isolated\":" << result.fifo_isolated
        << ",\"foreign_rejected\":" << result.foreign_rejected << ",\"close_releases_links\":" << result.close_releases_links
        << ",\"posts_during_drain_deferred\":" << result.posts_during_drain_deferred << '}';
}

template<class Engine>
int run(std::string_view mode, int size) {
    std::vector<std::vector<EventRecord>> cycles;
    if constexpr (counted) {
        cycles.push_back(Cycle<Engine>(size, true).run());
    } else {
        for (int i = 0; i < warmup; ++i) Cycle<Engine>(size, false).run();
        for (int i = 0; i < rounds; ++i) cycles.push_back(Cycle<Engine>(size, true).run());
    }
    auto& out = std::cout;
    out << "{\"schema_version\":1,\"mode\":";
    json::string(out, mode);
    out << ",\"size\":" << size << ",\"kind\":\"" << (counted ? "counts" : "timing")
        << "\",\"warmup_cycles\":" << (counted ? 0 : warmup) << ",\"cycles\":";
    json::array(out, cycles, [&](const auto& cycle) { json::array(out, cycle, write_event); });
    out << ",\"async\":";
    if constexpr (counted) write_async(async_proof<Engine>()); else out << "null";
    out << "}\n";
    return out ? 0 : 1;
}
} // namespace
} // namespace graphics_ui::state_study

int main(int argc, char** argv) try {
    using namespace graphics_ui::state_study;
    check(argc == 3, "Usage: gui_state_model_<kind> <explicit|observable|computed|signal> <32|256|1024>");
    const std::string_view mode(argv[1]), size_text(argv[2]);
    int size{};
    const auto parsed = std::from_chars(size_text.data(), size_text.data() + size_text.size(), size);
    check(parsed.ec == std::errc{} && parsed.ptr == size_text.data() + size_text.size() &&
          (size == 32 || size == 256 || size == 1024), "Unsupported registered state size");
    if (mode == "explicit") return run<Explicit>(mode, size);
    if (mode == "observable") return run<Observable>(mode, size);
    if (mode == "computed") return run<Computed>(mode, size);
    if (mode == "signal") return run<Signals>(mode, size);
    throw std::invalid_argument("Unknown state model");
} catch (const std::exception& error) {
    std::cerr << "State model study failed: " << error.what() << '\n';
    return 1;
}
