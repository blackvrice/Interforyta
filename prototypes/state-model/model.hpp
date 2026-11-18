#pragma once

#include "engine.hpp"
#include <array>
#include <atomic>
#include <climits>
#include <deque>
#include <mutex>
#include <span>
#include <thread>

namespace graphics_ui::state_study {

inline constexpr int first = 0, second = 1, selector = 2, local = 3, slots = 2;
inline constexpr int queue_limit = 64;
using Values = std::vector<int>;

struct Edit { int field, value; };
struct Target { std::uint64_t owner; int row; unsigned generation; };
struct Action { std::vector<Edit> edits; std::optional<Target> target; };
enum class Status { changed, unchanged, invalid, stale };

inline Values initial(int size) {
    Values values(local + static_cast<std::size_t>(size));
    values[first] = 2;
    values[second] = 11;
    for (int row = 0; row < size; ++row) values[local + row] = row % 7;
    return values;
}
inline int branch(const Values& values) { return values[selector] ? second : first; }

struct Notice { int row, slot, value; auto operator<=>(const Notice&) const = default; };
struct Metrics { std::uint64_t invalidations{}, evaluations{}, slot_calls{}, notifications{}; };
struct Connections { std::size_t inputs{}, outputs{}; };

class Sink {
    inline static std::atomic<std::uint64_t> next_owner_{};
    struct Binding {
        unsigned generation{};
        bool mounted{};
        std::array<std::optional<int>, slots> last;
    };
    const std::uint64_t owner_ = ++next_owner_;
    std::vector<Binding> rows_;
    std::vector<Notice> pending_;
#ifdef GUI_STATE_MODEL_COUNTS
    Metrics metrics_;
#endif
public:
    explicit Sink(int size) : rows_(size) { pending_.reserve(std::size_t(size) * slots); }

    void track(std::uint64_t Metrics::* counter) {
#ifdef GUI_STATE_MODEL_COUNTS
        ++(metrics_.*counter);
#else
        (void)counter;
#endif
    }
    int evaluate(const Values& values, int row) {
        track(&Metrics::evaluations);
        return values[branch(values)] + 2 * values[local + row];
    }
    void deliver(int row, int slot, int value) {
        track(&Metrics::slot_calls);
        auto& last = rows_.at(row).last.at(slot);
        const int output = slot == 0 ? value : 3 * value + 1;
        if (last == output) return;
        pending_.push_back({row, slot, output});
        last = output;
        track(&Metrics::notifications);
    }
    Target mount(int row) {
        auto& item = rows_.at(row);
        if (item.mounted || item.generation == UINT_MAX) throw std::logic_error("Invalid mount or exhausted generation");
        item.mounted = true;
        return {owner_, row, ++item.generation};
    }
    bool valid(Target target) const {
        return target.owner == owner_ && target.row >= 0 && std::size_t(target.row) < rows_.size() && rows_[target.row].mounted &&
            rows_[target.row].generation == target.generation;
    }
    bool mounted(int row) const { return rows_[row].mounted; }
    void unmount(int row) {
        auto& item = rows_.at(row);
        if (!item.mounted) throw std::logic_error("Unmounted binding");
        item.mounted = false;
        item.last = {};
    }
    void begin() {
        pending_.clear();
#ifdef GUI_STATE_MODEL_COUNTS
        metrics_ = {};
#endif
    }
    const std::vector<Notice>& pending() const { return pending_; }
#ifdef GUI_STATE_MODEL_COUNTS
    const Metrics& metrics() const { return metrics_; }
#endif
};

inline void notify_slots(Sink& sink, int row, int value) {
    for (int slot = 0; slot < slots; ++slot) sink.deliver(row, slot, value);
}

class Dirty {
    std::vector<bool> flags_;
    std::vector<int> queue_;
public:
    explicit Dirty(int size) : flags_(size) { queue_.reserve(size); }
    void mark(int index) {
        if (flags_[index]) return;
        queue_.push_back(index);
        flags_[index] = true;
    }
    template<class Visit>
    void dispatch(Visit visit) {
        std::sort(queue_.begin(), queue_.end());
        for (const int index : queue_) {
            flags_[index] = false;
            visit(index);
        }
        queue_.clear();
    }
};

inline void apply(Values& values, std::span<const Edit> edits) {
    for (const auto edit : edits) values[edit.field] = edit.value;
}

class Explicit {
    Sink& sink_;
    Dirty dirty_;
    cpp_builder::State<Values> state_;
    std::vector<cpp_builder::Subscription> subscriptions_;
    void render(int row) {
        for (int slot = 0; slot < slots; ++slot) sink_.deliver(row, slot, sink_.evaluate(values(), row));
    }
public:
    Explicit(Sink& sink, int size) : sink_(sink), dirty_(size), state_(initial(size)), subscriptions_(size) {}
    const Values& values() const { return state_.get(); }
    void mount(int row) {
        subscriptions_[row] = state_.subscribe([this, row] {
            sink_.track(&Metrics::invalidations);
            dirty_.mark(row);
        });
        render(row);
    }
    void unmount(int row) { subscriptions_[row].reset(); }
    void commit(std::span<const Edit> edits) {
        state_.update([&](Values& values) { apply(values, edits); });
        dirty_.dispatch([this](int row) { render(row); });
    }
    Connections connections() const { return {state_.subscribers(), 0}; }
};

class Links {
    std::vector<std::set<int>> targets_;
    std::size_t size_{};
public:
    explicit Links(int size) : targets_(local + std::size_t(size)) {}
    void connect(int field, int binding) { size_ += targets_[field].insert(binding).second; }
    void disconnect(int field, int binding) { size_ -= targets_[field].erase(binding); }
    void invalidate(std::span<const Edit> edits, Dirty& dirty, Sink& sink) const {
        for (const auto edit : edits) for (const int target : targets_[edit.field]) {
            sink.track(&Metrics::invalidations);
            dirty.mark(target);
        }
    }
    std::size_t size() const { return size_; }
};

class Observable {
    Sink& sink_;
    Values values_;
    Links links_;
    Dirty dirty_;
    void render(int binding) {
        const int row = binding / slots;
        sink_.deliver(row, binding % slots, sink_.evaluate(values_, row));
    }
public:
    Observable(Sink& sink, int size) : sink_(sink), values_(initial(size)), links_(size), dirty_(size * slots) {}
    const Values& values() const { return values_; }
    void mount(int row) {
        for (int slot = 0; slot < slots; ++slot) {
            const int binding = row * slots + slot;
            for (const int field : {first, second, selector, local + row}) links_.connect(field, binding);
            render(binding);
        }
    }
    void unmount(int row) {
        for (int slot = 0; slot < slots; ++slot)
            for (const int field : {first, second, selector, local + row}) links_.disconnect(field, row * slots + slot);
    }
    void commit(std::span<const Edit> edits) {
        apply(values_, edits);
        links_.invalidate(edits, dirty_, sink_);
        dirty_.dispatch([this](int binding) { render(binding); });
    }
    Connections connections() const { return {links_.size(), 0}; }
};

class Computed {
    struct Cache { int source, value; bool dirty = true; };
    Sink& sink_;
    Values values_;
    Links links_;
    Dirty dirty_;
    std::vector<std::optional<Cache>> computed_;
    std::size_t mounted_{};

    int read(int row) {
        auto& cache = computed_[row].value();
        if (cache.dirty) {
            const int selected = branch(values_);
            if (selected != cache.source) {
                links_.connect(selected, row);
                links_.disconnect(cache.source, row);
                cache.source = selected;
            }
            cache.value = sink_.evaluate(values_, row);
            cache.dirty = false;
        }
        return cache.value;
    }
    void render(int row) {
        for (int slot = 0; slot < slots; ++slot) sink_.deliver(row, slot, read(row));
    }
public:
    Computed(Sink& sink, int size) : sink_(sink), values_(initial(size)), links_(size), dirty_(size), computed_(size) {}
    const Values& values() const { return values_; }
    void mount(int row) {
        const int source = branch(values_);
        computed_[row].emplace(Cache{source, 0});
        for (const int field : {selector, source, local + row}) links_.connect(field, row);
        ++mounted_;
        render(row);
    }
    void unmount(int row) {
        for (const int field : {selector, computed_[row]->source, local + row}) links_.disconnect(field, row);
        computed_[row].reset();
        --mounted_;
    }
    void commit(std::span<const Edit> edits) {
        apply(values_, edits);
        links_.invalidate(edits, dirty_, sink_);
        dirty_.dispatch([&](int row) {
            computed_[row]->dirty = true;
            render(row);
        });
    }
    Connections connections() const { return {links_.size(), mounted_ * slots}; }
};

class Signals {
    using Topic = std::array<std::function<void(int)>, slots>;
    Sink& sink_;
    Values values_;
    std::map<int, Topic> topics_;
    void publish(int row, const Topic& topic) {
        sink_.track(&Metrics::invalidations);
        const auto value = sink_.evaluate(values_, row);
        for (const auto& emit : topic) emit(value);
    }
public:
    Signals(Sink& sink, int size) : sink_(sink), values_(initial(size)) {}
    const Values& values() const { return values_; }
    void mount(int row) {
        auto& topic = topics_.try_emplace(row).first->second;
        for (int slot = 0; slot < slots; ++slot)
            topic[slot] = [this, row, slot](int value) { sink_.deliver(row, slot, value); };
        const auto value = sink_.evaluate(values_, row);
        for (const auto& emit : topic) emit(value);
    }
    void unmount(int row) { topics_.erase(row); }
    void commit(std::span<const Edit> edits) {
        apply(values_, edits);
        const int selected = branch(values_);
        if (std::any_of(edits.begin(), edits.end(), [=](Edit edit) { return edit.field == selector || edit.field == selected; })) {
            for (const auto& [row, topic] : topics_) publish(row, topic);
            return;
        }
        for (const auto edit : edits) if (edit.field >= local) {
            const int row = edit.field - local;
            const auto found = topics_.find(row);
            if (found != topics_.end()) publish(row, found->second);
        }
    }
    Connections connections() const { return {0, topics_.size() * slots}; }
};

class Inbox {
    std::mutex mutex_;
    std::deque<Action> queue_;
    bool closed_{};
public:
    bool post(Action work) {
        const auto lock = std::scoped_lock(mutex_);
        if (closed_ || queue_.size() == queue_limit) return false;
        queue_.push_back(std::move(work));
        return true;
    }
    std::deque<Action> take() {
        const auto lock = std::scoped_lock(mutex_);
        std::deque<Action> batch;
        batch.swap(queue_);
        return batch;
    }
    std::size_t close() {
        const auto lock = std::scoped_lock(mutex_);
        closed_ = true;
        const auto dropped = queue_.size();
        queue_.clear();
        return dropped;
    }
};

class Sender {
    std::weak_ptr<Inbox> inbox_;
public:
    explicit Sender(std::weak_ptr<Inbox> inbox) : inbox_(std::move(inbox)) {}
    bool post(Action work) const {
        const auto receiver = inbox_.lock();
        return receiver && receiver->post(std::move(work));
    }
};

template<class Engine>
class Model {
    std::thread::id owner_ = std::this_thread::get_id();
    const int size_;
    Sink sink_;
    Engine engine_;
    std::shared_ptr<Inbox> inbox_ = std::make_shared<Inbox>();
    bool closed_{};
    void require_owner() const {
        if (std::this_thread::get_id() != owner_) throw std::logic_error("State operation requires owner thread");
        if (closed_) throw std::logic_error("State owner is closed");
    }
    static int checked_size(int size) {
        if (size < 2 || size > 4096) throw std::invalid_argument("Invalid state model size");
        return size;
    }
    bool valid(Edit edit) const {
        return edit.field >= 0 && std::size_t(edit.field) < values().size() &&
            (edit.field == selector ? (edit.value == 0 || edit.value == 1) : (edit.value >= -1024 && edit.value <= 1024));
    }
public:
    explicit Model(int size) : size_(checked_size(size)), sink_(size_), engine_(sink_, size_) {}
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;
    ~Model() { inbox_->close(); }
    const Values& values() const { return engine_.values(); }
    auto connections() const { return engine_.connections(); }
    const Sink& sink() const { return sink_; }
    Sender sender() const { return Sender(inbox_); }

    void begin() { require_owner(); sink_.begin(); }
    Target mount(int row) {
        require_owner();
        const auto target = sink_.mount(row);
        engine_.mount(row);
        return target;
    }
    void unmount(int row) { require_owner(); sink_.unmount(row); engine_.unmount(row); }
    Status commit(const Action& work) {
        require_owner();
        if (work.target && !sink_.valid(*work.target)) return Status::stale;
        std::vector<Edit> latest;
        latest.reserve(work.edits.size());
        for (const auto edit : work.edits) {
            if (!valid(edit) || (work.target && edit.field != local + work.target->row)) return Status::invalid;
            const auto entry = std::lower_bound(latest.begin(), latest.end(), edit.field,
                [](Edit a, int field) { return a.field < field; });
            if (entry != latest.end() && entry->field == edit.field) entry->value = edit.value;
            else latest.insert(entry, edit);
        }
        std::erase_if(latest, [&](Edit edit) { return values()[edit.field] == edit.value; });
        if (latest.empty()) return Status::unchanged;
        engine_.commit(latest);
        return Status::changed;
    }
    template<class Observe>
    void drain(Observe observe) {
        require_owner();
        for (const auto& work : inbox_->take()) {
            begin();
            observe(commit(work), sink_.pending());
        }
    }
    std::size_t close() {
        require_owner();
        const auto dropped = inbox_->close();
        for (int row = 0; row < size_; ++row) if (sink_.mounted(row)) unmount(row);
        closed_ = true;
        return dropped;
    }
};

} // namespace graphics_ui::state_study
