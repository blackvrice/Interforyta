#pragma once
#include "app.hpp"
#include "nested_state_input.hpp"
#include <limits>

// Builder-only research host. Shared input contains domain actions, never expected state.
namespace graphics_ui::cpp_builder::nested {
using Path = std::vector<std::pair<std::string, std::string>>;
using Node = nested_input::Node;
using Forest = std::vector<Node>;
inline constexpr auto limit = std::numeric_limits<std::int64_t>::max();
inline void check(bool ok) { if (!ok) throw std::invalid_argument("Invalid nested Builder update"); }
inline Path path(const nested_input::Path& input) {
    Path result; for (const auto& s : input) result.emplace_back(s.type, s.key); return result;
}
inline bool prefix(const Path& value, const Path& parent) {
    return value.size() >= parent.size() && std::equal(parent.begin(), parent.end(), value.begin());
}
inline std::string render_id(const Path& value) {
    constexpr char hex[] = "0123456789abcdef";
    auto encode = [&](const std::string& text) {
        std::string out; for (unsigned char c : text) { out += hex[c >> 4]; out += hex[c & 15]; } return out;
    };
    std::string out = "nested";
    for (const auto& [type, key] : value) out += "." + encode(type) + ":" + encode(key);
    return out;
}
inline void valid_text(const std::string& value, std::size_t bytes, bool empty = false) {
    (void)research::utf8_length(value);
    check((empty || !value.empty()) && value.size() <= bytes);
    for (unsigned char c : value) check(c >= 32 && c != 127);
}
inline void validate(const Forest& roots) {
    std::size_t count = 0;
    std::function<void(const Forest&, int)> visit = [&](const Forest& nodes, int depth) {
        check(depth <= 6); std::set<std::string> keys;
        for (const auto& node : nodes) {
            check(++count <= 64 && keys.insert(node.key).second && node.initial >= 0);
            check(node.type == "Panel" || node.type == "Group" || node.type == "Counter" || node.type == "CounterAlt");
            valid_text(node.key, 32); valid_text(node.title, 128, true);
            if (!node.children.empty()) visit(node.children, depth + 1);
        }
    };
    visit(roots, 1);
}
struct Cell { std::int64_t count{}, generation{}; bool visible{}; };
struct Model {
    Forest tree;
    std::map<Path, Cell> cells;
    std::vector<Path> postorder;
    std::int64_t created{}, released{}, revision{};
    std::string slot;
};
struct Journal { std::string kind; Path path; std::int64_t generation{}, initial{}; };
struct Active { Path path; const Node* node; bool visible; };
inline auto traversal(const Forest& roots) {
    std::vector<Active> active; std::vector<Path> postorder;
    std::function<void(const Forest&, Path, bool)> visit = [&](const Forest& nodes, Path parent, bool visible) {
        for (const auto& node : nodes) if (node.present) {
            auto current = parent; current.emplace_back(node.type, node.key);
            const bool shown = visible && node.visible;
            active.push_back({current, &node, shown}); visit(node.children, current, shown); postorder.push_back(current);
        }
    };
    visit(roots, {}, true); return std::pair{active, postorder};
}
inline std::vector<Journal> reconcile(Model& model, const std::vector<Path>& force = {}) {
    const auto [active, postorder] = traversal(model.tree);
    std::set<Path> paths, removed;
    for (const auto& item : active) paths.insert(item.path);
    for (const auto& [p, cell] : model.cells) {
        (void)cell;
        if (!paths.contains(p) || std::any_of(force.begin(), force.end(), [&](const auto& f) { return prefix(p, f); })) removed.insert(p);
    }
    std::vector<Journal> journal;
    for (const auto& p : model.postorder) if (removed.contains(p)) {
        journal.push_back({"unmount", p, model.cells.at(p).generation, 0}); ++model.released;
    }
    std::map<Path, Cell> next;
    for (const auto& item : active) {
        Cell cell;
        if (model.cells.contains(item.path) && !removed.contains(item.path)) cell = model.cells.at(item.path);
        else {
            if (model.created == limit) throw std::overflow_error("Nested generation overflow");
            cell = {item.node->initial, ++model.created, item.visible};
            journal.push_back({"mount", item.path, cell.generation, item.node->initial});
        }
        cell.visible = item.visible; next.emplace(item.path, cell);
    }
    model.cells = std::move(next); model.postorder = postorder;
    check(model.created - model.released == static_cast<std::int64_t>(model.cells.size())); return journal;
}
struct Location { Forest* siblings; std::size_t index; Node& node() const { return siblings->at(index); } };
inline Location locate(Forest& roots, const Path& p) {
    check(!p.empty()); auto* nodes = &roots;
    for (std::size_t depth = 0; depth < p.size(); ++depth) {
        auto found = std::find_if(nodes->begin(), nodes->end(), [&](const auto& n) { return std::pair{n.type, n.key} == p[depth]; });
        check(found != nodes->end());
        const auto index = static_cast<std::size_t>(found - nodes->begin());
        if (depth + 1 == p.size()) return {nodes, index};
        nodes = &found->children;
    }
    throw std::logic_error("Unreachable nested path");
}
inline Forest& children(Forest& roots, const Path& p) { return p.empty() ? roots : locate(roots, p).node().children; }
inline std::vector<Journal> transaction(State<Model>& state, const std::vector<nested_input::Update>& updates) {
    std::vector<Journal> journal;
    state.update([&](Model& staged) {
        check(!updates.empty() && updates.size() <= 16); std::vector<Path> force;
        for (const auto& u : updates) {
            const auto p = path(u.path), parent = path(u.parent);
            if (u.op == "reverse" || u.op == "insert") {
                auto& target = children(staged.tree, parent);
                if (u.op == "reverse") std::reverse(target.begin(), target.end());
                else { check(u.index >= 0 && static_cast<std::size_t>(u.index) <= target.size()); target.insert(target.begin() + u.index, u.node); }
                continue;
            }
            auto location = locate(staged.tree, p); auto& n = location.node();
            if (u.op == "move") {
                check(!prefix(parent, p)); auto moved = std::move(n);
                location.siblings->erase(location.siblings->begin() + location.index);
                auto& target = children(staged.tree, parent);
                check(u.index >= 0 && static_cast<std::size_t>(u.index) <= target.size()); target.insert(target.begin() + u.index, std::move(moved));
            } else if (u.op == "erase") location.siblings->erase(location.siblings->begin() + location.index);
            else if (u.op == "set_title") n.title = u.text;
            else if (u.op == "set_initial") n.initial = u.number;
            else if (u.op == "set_present") n.present = u.flag;
            else if (u.op == "set_visible") n.visible = u.flag;
            else if (u.op == "set_type") n.type = u.text;
            else if (u.op == "reset_value") { check(staged.cells.contains(p)); staged.cells.at(p).count = n.initial; }
            else if (u.op == "remount") { check(staged.cells.contains(p)); force.push_back(p); }
            else check(false);
        }
        validate(staged.tree); journal = reconcile(staged, force);
        if (staged.revision == limit) throw std::overflow_error("Nested revision overflow");
        ++staged.revision;
    });
    return journal;
}
struct Execution { std::size_t prepares{}, frames{}, callbacks{}, sent{}; };
struct Owner {
    std::int64_t token;
    State<Model> state;
    std::unique_ptr<View> view;
    std::shared_ptr<Execution> execution;
    Owner(std::int64_t token_, Model model, std::shared_ptr<Execution> counts)
        : token(token_), state(std::move(model)), execution(std::move(counts)) {}
    static std::shared_ptr<Owner> make(std::int64_t token, Model model, std::shared_ptr<Execution> execution) {
        auto owner = std::make_shared<Owner>(token, std::move(model), std::move(execution));
        owner->view = std::make_unique<View>([weak = std::weak_ptr<Owner>(owner)] {
            auto o = weak.lock(); if (!o) throw std::logic_error("Dead nested Builder owner");
            const auto& m = o->state.get(); auto root = element("nested.root", "canvas");
            root.add(element("nested.owner", "label").label("Owner: " + m.slot).at(24, 20, 1000, 32));
            int index = 0;
            for (const auto& item : traversal(m.tree).first) if (item.visible) {
                const auto& cell = m.cells.at(item.path); const auto id = render_id(item.path);
                const int x = 24 + (static_cast<int>(item.path.size()) - 1) * 48, y = 80 + index++ * 64;
                root.add(element(id + ".counter", "metric").label(item.node->title + ": " + std::to_string(cell.count))
                    .bind(cell.count).at(x, y, 400, 40));
                root.add(element(id + ".increment", "button").label("Increment").at(x + 416, y, 140, 32)
                    .event([weak, p = item.path, generation = cell.generation](const pc::Value& value) {
                        auto live = weak.lock(); if (!live) throw std::logic_error("Dead nested callback");
                        ++live->execution->callbacks; (void)event_value<std::monostate>(value);
                        live->state.update([&](Model& next) {
                            auto& c = next.cells.at(p); check(c.generation == generation && c.visible);
                            if (c.count == limit || next.revision == limit) throw std::overflow_error("Nested increment overflow");
                            ++c.count; ++next.revision;
                        });
                        ++live->execution->sent;
                    }));
            }
            return Tree{std::move(root), theme(true)};
        });
        owner->view->watch(owner->state); return owner;
    }
    void prepare() { ++execution->prepares; view->prepare(1440, 900); }
    pc::Frame frame(int sequence, const std::string& event) {
        prepare(); ++execution->frames; return view->record_prepared("nested_state", sequence, event);
    }
};
struct Lease { std::weak_ptr<Owner> owner; Path path; std::int64_t generation{}; };
struct Slot { std::string name, status = "vacant"; std::int64_t token{}; };
struct Entry {
    std::int64_t token;
    std::shared_ptr<Owner> active;
    std::optional<Model> retired;
    std::weak_ptr<Owner> witness;
    std::shared_ptr<const Counters> native;
    const Model& model() const { return active ? active->state.get() : retired.value(); }
};
struct Result { std::string op, status = "committed"; std::vector<Journal> journal; };
class Host {
public:
    std::vector<Entry> owners;
    std::vector<Slot> slots{{"main"}, {"peer"}, {"moved"}};
    std::map<std::string, Lease> leases;
    std::shared_ptr<Execution> execution = std::make_shared<Execution>();
    Slot& slot(const std::string& name) {
        auto found = std::find_if(slots.begin(), slots.end(), [&](const auto& s) { return s.name == name; });
        check(found != slots.end()); return *found;
    }
    std::shared_ptr<Owner> owner(const std::string& name) {
        const auto& s = slot(name); return s.status == "active" ? owners.at(static_cast<std::size_t>(s.token - 1)).active : nullptr;
    }
    static Lease capture(const std::shared_ptr<Owner>& o, const Path& p) {
        if (!o) return {}; const auto& cells = o->state.get().cells;
        const auto found = cells.find(p); return found == cells.end() ? Lease{} : Lease{o, p, found->second.generation};
    }
    std::string send(const Lease* lease, const nested_input::Action& action) {
        if (!lease) return "rejected-stale";
        auto o = lease->owner.lock(); if (!o) return "rejected-owner";
        const auto& cells = o->state.get().cells; const auto found = cells.find(lease->path);
        if (found == cells.end() || found->second.generation != lease->generation) return "rejected-stale";
        if (!found->second.visible) return "rejected-hidden";
        // Resolve only after owner/instance/visibility checks. Actual View callback validates payload and commits State.
        o->prepare(); const auto binding = o->view->handle(render_id(lease->path) + ".increment");
        try {
            if (!binding.send(action.payload == "bool" ? pc::Value(action.boolean) : pc::Value{}))
                throw std::logic_error("Current nested Builder binding missing");
            return "sent";
        } catch (const std::overflow_error&) { return "rejected-overflow"; }
        catch (const std::invalid_argument&) { return "rejected-type"; }
    }
    Result perform(const nested_input::Action& a) {
        Result r{a.op}; auto o = a.owner.empty() ? nullptr : owner(a.owner);
        if (a.op == "create") {
            if (o) r.status = "rejected-owner";
            else {
                Model m; m.tree = nested_input::initial_tree(); m.slot = a.owner; validate(m.tree); r.journal = reconcile(m);
                const auto token = static_cast<std::int64_t>(owners.size() + 1); o = Owner::make(token, std::move(m), execution);
                owners.push_back({token, o, {}, o, o->view->counters()}); slot(a.owner) = {a.owner, "active", token};
            }
        } else if (a.op == "send_saved") {
            auto found = leases.find(a.lease); r.status = send(found == leases.end() ? nullptr : &found->second, a);
        } else if (!o) r.status = "rejected-owner";
        else if (a.op == "transaction") {
            try { r.journal = transaction(o->state, a.updates); }
            catch (const std::overflow_error&) { r.status = "rejected-overflow"; }
            catch (const std::invalid_argument&) { r.status = "rejected-update"; }
        } else if (a.op == "send" || a.op == "capture") {
            const auto p = path(a.path); auto lease = capture(o, p); const auto found = o->state.get().cells.find(p);
            if (a.op == "send") r.status = send(found == o->state.get().cells.end() ? nullptr : &lease, a);
            else if (found == o->state.get().cells.end()) r.status = "rejected-stale";
            else if (!found->second.visible) r.status = "rejected-hidden";
            else { leases.insert_or_assign(a.lease, std::move(lease)); r.status = "saved"; }
        } else if (a.op == "move_owner") {
            if (slot(a.to).status == "active") r.status = "rejected-owner";
            else {
                o->state.update([&](Model& m) { m.slot = a.to; });
                slot(a.owner) = {a.owner, "moved-from", o->token}; slot(a.to) = {a.to, "active", o->token};
            }
        } else if (a.op == "destroy") {
            o->state.update([&](Model& m) { m.tree.clear(); r.journal = reconcile(m); });
            auto& entry = owners.at(static_cast<std::size_t>(o->token - 1)); entry.retired = o->state.get();
            slot(a.owner) = {a.owner, "destroyed", o->token}; entry.active.reset(); o.reset();
            check(entry.witness.expired() && entry.native->live == 0 && entry.native->created == entry.native->destroyed);
        } else check(false);
        return r;
    }
};
} // namespace graphics_ui::cpp_builder::nested
