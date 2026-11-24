#pragma once

#include "engine.hpp"
#include <atomic>
#include <deque>
#include <mutex>
#include <stop_token>
#include <thread>
#include <type_traits>

namespace graphics_ui::lifecycle_study {

enum class Kind { root, group, card, text, alternate };
struct Key { Kind kind; int id; auto operator<=>(const Key&) const = default; };
using Path = std::vector<Key>;

struct Decl;
using Tree = std::shared_ptr<const Decl>;
struct Decl {
    Key key;
    int initial{}, props{};
    bool present = true, visible = true;
    std::vector<Tree> children;
};
inline Tree node(Decl decl) { return std::make_shared<const Decl>(std::move(decl)); }

struct FrameCell {
    Path path;
    int initial, props, value, source;
    std::uint64_t generation;
    unsigned notices;
    bool visible;
    auto operator<=>(const FrameCell&) const = default;
};
struct Frame {
    std::uint64_t revision;
    std::size_t subscriptions;
    std::vector<FrameCell> cells;
    auto operator<=>(const Frame&) const = default;
};

enum class Mode { retained, immediate };
struct Work { unsigned visited{}, built{}, reused{}; };
struct Changes { unsigned mounted{}, released{}; };
struct StagedFailure : std::runtime_error { StagedFailure() : std::runtime_error("Injected lifecycle commit failure") {} };

inline void validate(const Tree& tree) {
    unsigned count{};
    auto visit = [&](auto&& self, const Tree& item, unsigned depth) -> void {
        if (!item || ++count > 4096 || depth > 16) throw std::invalid_argument("Invalid declaration size or depth");
        const auto& [key, initial, props, present, visible, children] = *item;
        (void)present;
        (void)visible;
        if (key.kind < Kind::root || key.kind > Kind::alternate || (key.kind == Kind::root) != (depth == 0) ||
            key.id < 0 || initial < -1024 || initial > 1024 || props < -4096 || props > 4096)
            throw std::invalid_argument("Invalid declaration fields");
        if (children.size() > 4096) throw std::invalid_argument("Too many declaration children");
        std::set<Key> siblings;
        for (const auto& child : children) {
            if (!child || !siblings.insert(child->key).second) throw std::invalid_argument("Duplicate sibling identity");
            self(self, child, depth + 1);
        }
    };
    if (tree) visit(visit, tree, 0);
}

struct Shape;
using Branch = std::shared_ptr<const Shape>;
struct Shape { Tree declaration; std::vector<Branch> children; };

inline Branch resolve(Mode mode, const Tree& input, const Branch& previous, Work& work) {
    if (!input || !input->present) return {};
#ifdef GUI_LIFECYCLE_COUNTS
    ++work.visited;
#endif
    if (mode == Mode::retained && previous && input == previous->declaration) {
#ifdef GUI_LIFECYCLE_COUNTS
        ++work.reused;
#endif
        return previous;
    }
    Shape next{input, {}};
    next.children.reserve(input->children.size());
    std::optional<std::map<Key, Branch>> previous_by_key;
    for (const auto& decl : input->children) {
        if (!decl->present) continue;
        Branch matching;
        if (mode == Mode::retained && previous && previous->declaration->key == input->key) {
            const auto index = next.children.size();
            const auto& old = previous->children;
            if (index < old.size() && old[index]->declaration->key == decl->key) {
                matching = old[index];
            } else if (index < old.size() || previous_by_key) {
                if (!previous_by_key) {
                    previous_by_key.emplace();
                    for (const auto& child : old) previous_by_key->emplace(child->declaration->key, child);
                }
                const auto found = previous_by_key->find(decl->key);
                if (found != previous_by_key->end()) matching = found->second;
            }
        }
        next.children.push_back(resolve(mode, decl, matching, work));
    }
#ifdef GUI_LIFECYCLE_COUNTS
    ++work.built;
#endif
    return std::make_shared<const Shape>(std::move(next));
}

template<class Visit>
void walk(const Branch& branch, Path& path, bool showing, const Visit& visit) {
    if (!branch) return;
    const auto& item = *branch->declaration;
    path.push_back(item.key);
    const bool visible = showing && item.visible;
    visit(path, item, visible);
    for (const auto& child : branch->children) walk(child, path, visible, visit);
    path.pop_back();
}

class Owner {
    struct Effect { std::uint64_t serial; std::stop_source stop; };
    struct Cell {
        std::uint64_t generation{};
        int value{}, source{};
        unsigned notices{};
        bool live = true;
        cpp_builder::Subscription subscription;
        std::map<unsigned, Effect> effects;

        void disconnect() noexcept {
            live = false;
            subscription.reset();
        }
        void stop_effects() noexcept {
            auto pending = std::move(effects);
            for (auto& [slot, effect] : pending) { (void)slot; effect.stop.request_stop(); }
        }
    };
public:
    class Lease {
        friend class Owner;
        std::uint64_t owner_{}, generation_{};
        std::weak_ptr<Cell> cell_;
    public:
        bool expired() const { return cell_.expired(); }
        std::uint64_t generation() const { return generation_; }
    };
    class Ticket {
        friend class Owner;
        Lease target_;
        unsigned slot_{};
        std::uint64_t serial_{};
        std::stop_token stop_;
    public:
        std::stop_token stop_token() const { return stop_; }
    };
    enum class Outcome { applied, stale, invalid };

private:
    struct Completion { Ticket ticket; int delta; };
    static constexpr std::size_t queue_limit_ = 32;
    class Queue {
        std::mutex lock_;
        std::deque<Completion> jobs_;
        bool closed_{};
    public:
        bool post(Completion job) {
            const auto lock = std::scoped_lock(lock_);
            if (closed_ || jobs_.size() >= queue_limit_) return false;
            jobs_.push_back(std::move(job));
            return true;
        }
        std::deque<Completion> take() {
            const auto lock = std::scoped_lock(lock_);
            std::deque<Completion> batch;
            batch.swap(jobs_);
            return batch;
        }
        std::size_t close() {
            const auto lock = std::scoped_lock(lock_);
            closed_ = true;
            const auto dropped = jobs_.size();
            jobs_.clear();
            return dropped;
        }
    };

public:
    class Sender {
        friend class Owner;
        std::weak_ptr<Queue> queue_;
        explicit Sender(const std::shared_ptr<Queue>& queue) : queue_(queue) {}
    public:
        bool post(const Ticket& ticket, int delta) const {
            const auto queue = queue_.lock();
            return queue && queue->post({ticket, delta});
        }
    };
    class Stage {
        friend class Owner;
        std::uint64_t owner_{}, revision_{};
        Branch tree_;
        Work work_;
    public:
        const Work& work() const { return work_; }
    };

private:
    using Registry = std::map<Path, std::shared_ptr<Cell>>;
    inline static std::atomic<std::uint64_t> next_owner_{};
    const std::uint64_t id_ = ++next_owner_;
    const std::thread::id thread_ = std::this_thread::get_id();
    const Mode mode_;
    std::uint64_t revision_{}, generation_{}, effect_serial_{};
    Branch structure_;
    Registry cells_;
    cpp_builder::State<int> source_{0};
    std::shared_ptr<Queue> queue_ = std::make_shared<Queue>();
    bool closed_{};

    void require_thread() const {
        if (std::this_thread::get_id() != thread_) throw std::logic_error("Lifecycle operation requires owner thread");
    }
    void require_live() const {
        require_thread();
        if (closed_) throw std::logic_error("Lifecycle owner closed");
    }
    std::shared_ptr<Cell> lock(const Lease& lease) const {
        if (lease.owner_ != id_) return {};
        auto cell = lease.cell_.lock();
        if (!cell || !cell->live || cell->generation != lease.generation_) return {};
        return cell;
    }
    void subscribe(const std::shared_ptr<Cell>& cell) {
        const int initial = source_.get();
        cell->source = initial;
        cell->subscription = source_.subscribe([weak = std::weak_ptr<Cell>(cell), this] {
            if (const auto current = weak.lock()) {
                current->source = source_.get();
                ++current->notices;
            }
        });
    }
    static bool can_add(int value, int delta) {
        return delta >= -1024 && delta <= 1024 && value + delta >= -4096 && value + delta <= 4096;
    }
    static void release(Registry& removed) {
        // A synchronous stop callback observes the published tree and its active subscriptions.
        for (auto& [path, cell] : removed) { (void)path; cell->disconnect(); }
        for (auto& [path, cell] : removed) { (void)path; cell->stop_effects(); }
    }
    void release_all() {
        auto removed = std::exchange(cells_, Registry{});
        structure_.reset();
        release(removed);
    }

public:
    explicit Owner(Mode mode) : mode_(mode) {}
    Owner(const Owner&) = delete;
    Owner& operator=(const Owner&) = delete;
    ~Owner() { closed_ = true; queue_->close(); release_all(); }

    Stage prepare(const Tree& input) const {
        require_live();
        validate(input);
        Stage stage;
        stage.owner_ = id_;
        stage.revision_ = revision_;
        stage.tree_ = resolve(mode_, input, structure_, stage.work_);
        return stage;
    }

    Changes commit(const Stage& stage, bool fail_after_staging = false) {
        return commit(stage, fail_after_staging, []() noexcept {});
    }

    // Install staged companion state after commit and before cancellation can call back.
    template<class Publish> requires std::is_nothrow_invocable_v<Publish&>
    Changes commit(const Stage& stage, bool fail_after_staging, Publish publish) {
        require_live();
        if (stage.owner_ != id_ || stage.revision_ != revision_) throw std::invalid_argument("Foreign or stale lifecycle stage");
        if (revision_ == UINT64_MAX) throw std::overflow_error("Lifecycle revisions exhausted");
        auto generation = generation_;
        Changes changes{};
        Registry next;
        std::vector<std::shared_ptr<Cell>> mounted;
        Path path;
        try {
            walk(stage.tree_, path, true, [&](const Path& key, const Decl& item, bool) {
                const auto previous = cells_.find(key);
                if (previous != cells_.end()) {
                    next.emplace(key, previous->second);
                } else {
                    if (generation == UINT64_MAX) throw std::overflow_error("Lifecycle generations exhausted");
                    auto cell = std::make_shared<Cell>();
                    cell->generation = ++generation;
                    cell->value = item.initial;
                    next.emplace(key, cell);
                    mounted.push_back(std::move(cell));
                }
            });
            for (const auto& cell : mounted) subscribe(cell);
            if (fail_after_staging) throw StagedFailure();
        } catch (...) {
            // Release staged references and any new subscriptions before the caller resumes.
            mounted.clear();
            next.clear();
            throw;
        }
        changes.mounted = static_cast<unsigned>(mounted.size());
        auto removed = std::exchange(cells_, std::move(next));
        structure_ = stage.tree_;
        generation_ = generation;
        ++revision_;
        std::erase_if(removed, [&](const auto& item) { return cells_.contains(item.first); });
        changes.released = static_cast<unsigned>(removed.size());
        publish();
        release(removed);
        return changes;
    }

    Frame frame() const {
        require_thread();
        Frame result{revision_, source_.subscribers(), {}};
        result.cells.reserve(cells_.size());
        Path path;
        walk(structure_, path, true, [&](const Path& key, const Decl& decl, bool visible) {
            const auto& cell = *cells_.at(key);
            result.cells.push_back({key, decl.initial, decl.props, cell.value, cell.source, cell.generation, cell.notices, visible});
        });
        return result;
    }

    Lease lease(const Path& key) const {
        require_live();
        const auto found = cells_.find(key);
        if (found == cells_.end()) return {};
        Lease result;
        result.owner_ = id_;
        result.generation_ = found->second->generation;
        result.cell_ = found->second;
        return result;
    }
    bool add(const Lease& lease, int delta) {
        require_live();
        const auto cell = lock(lease);
        if (!cell || !can_add(cell->value, delta)) return false;
        cell->value += delta;
        return true;
    }
    void broadcast(int value) {
        require_live();
        if (source_.get() != value) source_.set(value);
    }
    std::optional<Ticket> start(const Lease& lease, unsigned slot) {
        require_live();
        const auto cell = lock(lease);
        if (!cell || slot >= 4 || effect_serial_ == UINT64_MAX) return {};
        Effect next{effect_serial_ + 1, std::stop_source{}};
        const auto existing = cell->effects.find(slot);
        std::optional<std::stop_source> replaced;
        if (existing != cell->effects.end()) replaced = std::move(existing->second.stop);
        auto placed = cell->effects.insert_or_assign(slot, std::move(next)).first;
        ++effect_serial_;
        Ticket ticket;
        ticket.target_ = lease;
        ticket.slot_ = slot;
        ticket.serial_ = effect_serial_;
        ticket.stop_ = placed->second.stop.get_token();
        if (replaced) replaced->request_stop();
        return ticket;
    }
    bool cancel(const Ticket& ticket) {
        require_live();
        const auto cell = lock(ticket.target_);
        if (!cell) return false;
        const auto found = cell->effects.find(ticket.slot_);
        if (found == cell->effects.end() || found->second.serial != ticket.serial_) return false;
        auto stopped = std::move(found->second.stop);
        cell->effects.erase(found);
        stopped.request_stop();
        return true;
    }
    Outcome complete(const Ticket& ticket, int delta) {
        require_live();
        const auto cell = lock(ticket.target_);
        if (!cell) return Outcome::stale;
        const auto found = cell->effects.find(ticket.slot_);
        if (found == cell->effects.end() || found->second.serial != ticket.serial_) return Outcome::stale;
        if (!can_add(cell->value, delta)) return Outcome::invalid;
        cell->value += delta;
        cell->effects.erase(found);
        return Outcome::applied;
    }
    Sender sender() const { return Sender(queue_); }
    template<class Observe>
    void drain(Observe observe) {
        require_live();
        for (const auto& job : queue_->take()) observe(complete(job.ticket, job.delta));
    }
    std::size_t close() {
        require_live();
        const auto dropped = queue_->close();
        closed_ = true;
        release_all();
        return dropped;
    }
};

} // namespace graphics_ui::lifecycle_study
