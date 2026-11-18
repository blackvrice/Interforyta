#include "input.hpp"
#include <algorithm>
#include <atomic>
#include <limits>
#include <stdexcept>

namespace graphics_ui::platform_input {
namespace {
std::atomic<std::uint64_t> next_owner{};
constexpr std::size_t max_text = 4096;
void require(bool condition, const char* reason) {
    if (!condition) throw std::invalid_argument(reason);
}
Rect clip(Rect a, Rect b) {
    const int x = std::max(a.x, b.x), y = std::max(a.y, b.y);
    return {x, y, std::max(0, std::min(a.x + a.width, b.x + b.width) - x),
        std::max(0, std::min(a.y + a.height, b.y + b.height) - y)};
}
}

bool Rect::contains(int px, int py) const {
    return px >= x && py >= y && px < x + width && py < y + height;
}
bool valid_text(std::u16string_view text) {
    if (text.size() > max_text) return false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto unit = text[i];
        if (!unit || (0xdc00 <= unit && unit <= 0xdfff)) return false;
        if (0xd800 <= unit && unit <= 0xdbff) {
            if (++i == text.size() || text[i] < 0xdc00 || text[i] > 0xdfff) return false;
        }
    }
    return true;
}

Input::Input() : owner_(++next_owner) {}

void Input::replace(std::vector<Node> nodes) {
    require(!nodes.empty() && nodes.size() <= 1024, "Invalid input tree size");
    require(nodes.front().parent == 0 && nodes.front().role == Role::window, "Input tree needs a window root");
    std::map<int, Entry> staged;
    std::map<int, std::vector<int>> children;
    std::map<int, int> depth;
    auto generation = next_generation_;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const auto& n = nodes[i];
        require(n.id > 0 && !staged.contains(n.id), "Duplicate or invalid node identity");
        require(!n.name.empty() && valid_text(n.name) && valid_text(n.value), "Invalid semantic text");
        require(n.role == Role::edit || n.value.empty(), "Only edit nodes expose a text value");
        const auto r = n.bounds;
        require(r.x >= -32768 && r.x <= 32768 && r.y >= -32768 && r.y <= 32768
            && r.width >= 0 && r.width <= 32768 && r.height >= 0 && r.height <= 32768, "Invalid input bounds");
        Entry e{{owner_, 0, n.id}, r, n.visible, n.enabled, i};
        if (i) {
            require(n.role != Role::window && staged.contains(n.parent), "Invalid input parent");
            const auto& parent = staged.at(n.parent);
            depth[n.id] = depth.at(n.parent) + 1;
            require(depth[n.id] <= 32, "Input tree too deep");
            e.bounds = clip(r, parent.bounds);
            e.visible = n.visible && parent.visible;
            e.enabled = n.enabled && parent.enabled;
            children[n.parent].push_back(n.id);
        } else {
            depth[n.id] = 0;
        }
        const auto old = entries_.find(n.id);
        if (old != entries_.end() && nodes_[old->second.index].role == n.role) {
            e.token = old->second.token;
        } else {
            require(generation != std::numeric_limits<unsigned>::max(), "Input identities exhausted");
            e.token.generation = ++generation;
        }
        staged.emplace(n.id, e);
    }
    std::vector<int> preorder;
    auto walk = [&](auto&& self, int id) -> void {
        preorder.push_back(id);
        for (int child : children[id]) self(self, child);
    };
    walk(walk, nodes.front().id);
    nodes_ = std::move(nodes);
    entries_ = std::move(staged);
    preorder_ = std::move(preorder);
    next_generation_ = generation;
    route_.clear();
    if (focus_ && !eligible(*focus_, true)) set_focus(std::nullopt);
    if (capture_ && !eligible(*capture_, false)) capture_.reset();
}

bool Input::eligible(Element token, bool needs_focus) const {
    auto found = entries_.find(token.id);
    if (!active_ || found == entries_.end()) return false;
    const auto& e = found->second;
    return e.token == token && e.visible && e.enabled && (!needs_focus || nodes_[e.index].focusable);
}
bool Input::set_focus(std::optional<Element> token) {
    if (token && !eligible(*token, true)) return false;
    if (focus_ != token) {
        focus_ = token;
        composition_.reset();
    }
    return true;
}
bool Input::focus(int id) {
    auto found = entries_.find(id);
    return found != entries_.end() && set_focus(found->second.token);
}
void Input::activate(bool active) {
    active_ = active;
    route_.clear();
    if (!active) {
        set_focus(std::nullopt);
        cancel_mode();
    }
}
bool Input::tab(bool backwards) {
    std::vector<Element> order;
    for (int id : preorder_) {
        const auto token = entries_.at(id).token;
        if (eligible(token, true)) order.push_back(token);
    }
    if (order.empty()) return false;
    auto current = std::find(order.begin(), order.end(), focus_);
    if (current == order.end()) return set_focus(backwards ? order.back() : order.front());
    if (backwards) return set_focus(current == order.begin() ? order.back() : *std::prev(current));
    return set_focus(std::next(current) == order.end() ? order.front() : *std::next(current));
}
void Input::route(Event event, int target, int x, int y, int key) {
    std::vector<int> parents;
    for (int id = nodes_[entries_.at(target).index].parent; id; id = nodes_[entries_.at(id).index].parent) parents.push_back(id);
    for (auto it = parents.rbegin(); it != parents.rend(); ++it) route_.push_back({event, Phase::capture, *it, target, x, y, key});
    route_.push_back({event, Phase::target, target, target, x, y, key});
    for (int id : parents) route_.push_back({event, Phase::bubble, id, target, x, y, key});
}
bool Input::pointer(Event event, int x, int y) {
    route_.clear();
    if (!active_ || event == Event::key) return false;
    std::optional<Element> target = capture_;
    if (!target) for (auto it = preorder_.rbegin(); it != preorder_.rend(); ++it) {
        const auto& e = entries_.at(*it);
        if (e.visible && e.enabled && e.bounds.contains(x, y)) {
            target = e.token;
            break;
        }
    }
    if (target) {
        const auto& n = nodes_[entries_.at(target->id).index];
        if (event == Event::press) {
            if (n.focusable) set_focus(target);
            if (n.capture_on_press) capture_ = target;
        }
        route(event, target->id, x, y, 0);
    }
    if (event == Event::release) capture_lost();
    return target.has_value();
}
bool Input::key(int key_code) {
    route_.clear();
    if (!focus_) return false;
    route(Event::key, focus_->id, 0, 0, key_code);
    return true;
}
std::optional<ImeTicket> Input::start() {
    if (!focus_ || nodes_[entries_.at(focus_->id).index].role != Role::edit
        || next_composition_ == std::numeric_limits<std::uint64_t>::max()) return {};
    const auto ticket = ImeTicket{*focus_, ++next_composition_};
    composition_ = Composition{ticket, {}};
    return ticket;
}
bool Input::update(ImeTicket ticket, std::u16string_view text) {
    if (!composition_ || composition_->ticket != ticket || !valid_text(text)) return false;
    composition_->pending.assign(text);
    return true;
}
bool Input::append(Element token, std::u16string_view text) {
    if (!eligible(token, true) || !valid_text(text)) return false;
    auto& n = nodes_[entries_.at(token.id).index];
    if (n.role != Role::edit || text.size() + n.value.size() > max_text) return false;
    n.value.append(text);
    return true;
}
bool Input::commit(ImeTicket ticket, std::u16string_view text) {
    if (!composition_ || composition_->ticket != ticket || !append(ticket.target, text)) return false;
    composition_.reset();
    return true;
}
bool Input::end(ImeTicket ticket) {
    if (!composition_ || composition_->ticket != ticket) return false;
    composition_.reset();
    return true;
}
bool Input::type(std::u16string_view text) {
    return focus_ && !composition_ && append(*focus_, text);
}
std::vector<Semantic> Input::semantics() const {
    std::vector<Semantic> snapshot;
    for (int id : preorder_) {
        const auto& e = entries_.at(id);
        if (!e.visible) continue;
        const auto& n = nodes_[e.index];
        snapshot.push_back({e.token, n.parent, n.role, e.bounds, n.name,
            n.role == Role::edit ? std::optional(n.value) : std::nullopt, e.enabled,
            n.focusable && e.enabled, focus_ == e.token});
    }
    return snapshot;
}
} // namespace graphics_ui::platform_input
