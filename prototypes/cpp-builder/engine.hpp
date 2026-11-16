#pragma once
#include "recording.hpp"
#include <algorithm>
#include <functional>
#include <exception>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#ifdef GUI_MODEL_COPY_COUNTS
#include "transaction_probe.hpp"
#endif

// Candidate A only: single-threaded retained reconciliation and explicit state dependencies.
namespace graphics_ui::cpp_builder {
namespace pc = prototype_contract;
class Subscription {
    std::function<void()> disconnect_;
public:
    Subscription() = default;
    explicit Subscription(std::function<void()> fn) : disconnect_(std::move(fn)) {}
    Subscription(const Subscription&) = delete;
    Subscription& operator=(const Subscription&) = delete;
    Subscription(Subscription&& other) noexcept : disconnect_(std::exchange(other.disconnect_, {})) {}
    Subscription& operator=(Subscription&& other) noexcept {
        if (this != &other) { reset(); disconnect_ = std::exchange(other.disconnect_, {}); }
        return *this;
    }
    ~Subscription() { reset(); }
    void reset() { if (auto fn = std::exchange(disconnect_, {})) fn(); }
};

template<class T> class State {
    struct Cell { T value; std::size_t next{}; std::map<std::size_t, std::function<void()>> observers; };
    std::shared_ptr<Cell> cell_;
    Cell& cell() const { if (!cell_) throw std::logic_error("Moved-from builder State"); return *cell_; }
public:
    explicit State(T initial) : cell_(std::make_shared<Cell>(Cell{std::move(initial), 0, {}})) {}
    const T& get() const { return cell().value; }
    std::size_t subscribers() const { return cell().observers.size(); }
    Subscription subscribe(std::function<void()> fn) const {
        (void)cell();
        const auto id = ++cell_->next;
        cell_->observers.emplace(id, std::move(fn));
        return Subscription([weak = std::weak_ptr<Cell>(cell_), id] { if (auto cell = weak.lock()) cell->observers.erase(id); });
    }
    void set(T value) {
        (void)cell();
        auto owner = cell_;
        owner->value = std::move(value);
        // A listener may disconnect itself or a later listener during notification.
        std::vector<std::size_t> ids;
        for (const auto& [id, fn] : owner->observers) { (void)fn; ids.push_back(id); }
        std::exception_ptr failure;
        for (auto id : ids) if (auto found = owner->observers.find(id); found != owner->observers.end()) {
            auto fn = found->second;
            try { fn(); } catch (...) { if (!failure) failure = std::current_exception(); }
        }
        if (failure) std::rethrow_exception(failure);
    }
    template<class Edit> void update(Edit edit) {
#ifdef GUI_MODEL_COPY_COUNTS
        transaction_probe::attempt();
#endif
        T next = cell().value;
#ifdef GUI_MODEL_COPY_COUNTS
        transaction_probe::copied(next);
#endif
        edit(next);
        set(std::move(next));
    }
};

struct Layout {
    enum class Kind { fill, fixed, stretch, grid } kind = Kind::fill;
    int x{}, y{}, width{}, height{}, columns{}, index{}, gap{};
    pc::Rect resolve(pc::Rect parent) const {
        pc::Rect result = parent;
        if (kind == Kind::fixed) result = {parent.x + x, parent.y + y, width, height};
        else if (kind == Kind::stretch) result = {parent.x + x, parent.y + y, parent.width - x * 2, height};
        else if (kind == Kind::grid) {
            if (columns <= 0 || index < 0 || gap < 0) throw std::invalid_argument("Invalid builder grid");
            const int cell = (parent.width - 2 * x - (columns - 1) * gap) / columns;
            result = {parent.x + x + index % columns * (cell + gap),
                      parent.y + y + index / columns * (height + gap), cell, height};
        }
        if (result.width <= 0 || result.height <= 0) throw std::invalid_argument("Invalid builder bounds");
        return result;
    }
};
struct Element {
    std::string id, role, text;
    pc::Value value;
    bool enabled = true;
    Layout layout;
    std::function<void(const pc::Value&)> on_event;
    std::vector<Element> children;
    Element& label(std::string next) { text = std::move(next); return *this; }
    Element& bind(pc::Value next) { value = std::move(next); return *this; }
    Element& enable(bool next) { enabled = next; return *this; }
    Element& at(int x, int y, int width, int height) { layout = {Layout::Kind::fixed, x, y, width, height}; return *this; }
    Element& stretch(int margin, int y, int height) { layout = {Layout::Kind::stretch, margin, y, 0, height}; return *this; }
    Element& grid(int index, int columns, int margin, int top, int gap, int height) {
        layout = {Layout::Kind::grid, margin, top, 0, height, columns, index, gap}; return *this;
    }
    Element& event(std::function<void(const pc::Value&)> fn) { on_event = std::move(fn); return *this; }
    Element& add(Element child) { children.push_back(std::move(child)); return *this; }
    Element& add(std::vector<Element> items) {
        for (auto& item : items) children.push_back(std::move(item));
        return *this;
    }
};
inline Element element(std::string id, std::string role) { return {std::move(id), std::move(role), {}, {}, true, {}, {}, {}}; }
template<class Build> std::vector<Element> when(bool condition, Build build) {
    if (condition) return {build()};
    return {};
}
template<class Range, class Build> std::vector<Element> repeat(const Range& range, Build build) {
    std::vector<Element> result;
    int index = 0;
    for (const auto& item : range) result.push_back(build(item, index++));
    return result;
}
struct Theme { std::string background, surface, text, accent, error; };
struct Tree { Element root; Theme theme; };
struct Counters { std::size_t created{}, destroyed{}, live{}, rebuilds{}; };

class View {
    struct Instance { pc::Node node; std::function<void(const pc::Value&)> on_event; std::size_t generation{}; };
    struct Impl {
        std::function<Tree()> build;
        std::map<std::string, std::unique_ptr<Instance>> live;
        std::vector<std::string> order;
        std::vector<Subscription> subscriptions;
        std::shared_ptr<Counters> counters = std::make_shared<Counters>();
        Theme theme;
        int width{}, height{};
        std::size_t next_generation{};
        bool dirty = true;
        ~Impl() { counters->destroyed += live.size(); counters->live = 0; }
        void refresh() {
            if (!dirty || width <= 0 || height <= 0) return;
            Tree tree = build();
            std::vector<std::pair<pc::Node, std::function<void(const pc::Value&)>>> flat;
            std::set<std::string> ids;
            std::function<void(const Element&, pc::Rect)> visit = [&](const Element& item, pc::Rect parent) {
                if (item.id.empty() || !ids.insert(item.id).second) throw std::invalid_argument("Duplicate/empty builder ID: " + item.id);
                const auto bounds = item.layout.resolve(parent);
                if (auto found = live.find(item.id); found != live.end() && found->second->node.role != item.role)
                    throw std::invalid_argument("Builder role changed for stable ID: " + item.id);
                flat.emplace_back(pc::Node{item.id, item.role, bounds, item.text, item.value, item.enabled}, item.on_event);
                for (const auto& child : item.children) visit(child, bounds);
            };
            visit(tree.root, {0, 0, width, height});
            // Validate the entire description before changing the previous mounted tree.
            std::map<std::string, std::unique_ptr<Instance>> next;
            std::vector<std::string> next_order;
            for (auto& [node, callback] : flat) {
                const auto id = node.id;
                std::unique_ptr<Instance> instance;
                if (auto old = live.find(id); old != live.end()) instance = std::move(old->second);
                else { instance = std::make_unique<Instance>(); instance->generation = ++next_generation; ++counters->created; }
                instance->node = std::move(node);
                instance->on_event = std::move(callback);
                next_order.push_back(id);
                next.emplace(id, std::move(instance));
            }
            for (const auto& [id, instance] : live) { (void)id; if (instance) ++counters->destroyed; }
            live = std::move(next); order = std::move(next_order); theme = std::move(tree.theme);
            counters->live = live.size(); ++counters->rebuilds; dirty = false;
        }
    };
    std::shared_ptr<Impl> impl_;
    Impl& impl() const { if (!impl_) throw std::logic_error("Moved-from builder View"); return *impl_; }
public:
    class Handle {
        std::weak_ptr<Impl> owner_;
        std::string id_;
        std::size_t generation_{};
        friend class View;
        Handle(std::weak_ptr<Impl> owner, std::string id, std::size_t generation)
            : owner_(std::move(owner)), id_(std::move(id)), generation_(generation) {}
    public:
        bool send(const pc::Value& value = {}) const {
            auto owner = owner_.lock();
            if (!owner) return false;
            owner->refresh();
            auto found = owner->live.find(id_);
            if (found == owner->live.end() || found->second->generation != generation_
                || !found->second->node.enabled || !found->second->on_event) return false;
            auto callback = found->second->on_event;
            callback(value);
            return true;
        }
    };
    explicit View(std::function<Tree()> build) : impl_(std::make_shared<Impl>()) { impl_->build = std::move(build); }
    View(const View&) = delete;
    View& operator=(const View&) = delete;
    View(View&&) noexcept = default;
    View& operator=(View&&) noexcept = default;
    template<class T> void watch(const State<T>& state) {
        impl().subscriptions.push_back(state.subscribe([weak = std::weak_ptr<Impl>(impl_)] {
            if (auto owner = weak.lock()) owner->dirty = true;
        }));
    }
    std::shared_ptr<const Counters> counters() const { return impl().counters; }
    std::optional<std::size_t> generation(std::string_view id) const {
        auto& owner = impl(); owner.refresh();
        if (auto found = owner.live.find(std::string(id)); found != owner.live.end()) return found->second->generation;
        return std::nullopt;
    }
    Handle handle(std::string id) const {
        auto generation_id = generation(id);
        return Handle(impl_, std::move(id), generation_id.value_or(0));
    }
    void prepare(int width, int height) {
        auto& owner = impl();
        if (width <= 0 || height <= 0) throw std::invalid_argument("Invalid builder viewport");
        if (width != owner.width || height != owner.height) { owner.width = width; owner.height = height; owner.dirty = true; }
        owner.refresh();
    }
    pc::Frame record_prepared(std::string workload, int sequence, std::string event) const {
        const auto& owner = impl();
        if (owner.dirty || owner.width <= 0 || owner.height <= 0) throw std::logic_error("Builder view requires prepare before recording");
        pc::Frame result{std::move(workload), sequence, std::move(event), owner.width, owner.height, {}, {}};
        for (const auto& id : owner.order) {
            const auto& node = owner.live.at(id)->node;
            result.nodes.push_back(node);
            auto color = node.role == "canvas" ? owner.theme.background : node.role == "button" ? owner.theme.accent : owner.theme.surface;
            result.paint.push_back({"fill_rect", id, node.bounds, std::move(color), ""});
            if (!node.text.empty()) result.paint.push_back({"text", id, node.bounds,
                node.role == "error" ? owner.theme.error : owner.theme.text, node.text});
        }
        return result;
    }
    pc::Frame frame(std::string workload, int sequence, std::string event, int width, int height) {
        prepare(width, height);
        return record_prepared(std::move(workload), sequence, std::move(event));
    }
};
} // namespace graphics_ui::cpp_builder
