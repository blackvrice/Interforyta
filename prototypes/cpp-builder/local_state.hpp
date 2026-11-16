#pragma once
#include "app.hpp"
#include "local_state_input.hpp"
#include <array>
#include <limits>

namespace graphics_ui::cpp_builder {
// Candidate A owns typed local cells separately from the immutable row props.
class LocalComponents {
    using Key = std::pair<std::string, std::string>;
    struct Cell { std::int64_t count{}, generation{}; };
    struct Model {
        std::vector<local_input::Prop> props;
        std::map<Key, Cell> cells;
        std::int64_t created{}, released{};
        std::int64_t allocate() {
            if (created == std::numeric_limits<std::int64_t>::max()) throw std::overflow_error("Builder local generation overflow");
            return ++created;
        }
        void reconcile() {
            if (props.size() > 64) throw std::invalid_argument("Too many Builder local props");
            std::set<std::string> ids;
            for (const auto& prop : props) {
                if (prop.id.empty() || prop.id.size() > 64 || !std::all_of(prop.id.begin(), prop.id.end(), [](unsigned char c) {
                    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
                }) || !ids.insert(prop.id).second) throw std::invalid_argument("Invalid Builder local key");
            }
            std::map<Key, Cell> next;
            for (const std::string scope : {"left", "right"}) for (const auto& prop : props) {
                const Key key{scope, prop.id};
                auto old = cells.find(key);
                next.emplace(key, old == cells.end() ? Cell{0, allocate()} : old->second);
            }
            for (const auto& [key, cell] : cells) { (void)cell; if (!next.contains(key)) ++released; }
            cells = std::move(next);
        }
    };
    struct Owner {
        State<Model> state;
        explicit Owner(std::vector<local_input::Prop> props) : state([&] {
            Model model; model.props = std::move(props); model.reconcile(); return model;
        }()) {}
    };
    std::shared_ptr<Owner> owner_;
    const std::shared_ptr<Owner>& owner() const {
        if (!owner_) throw std::logic_error("Moved-from Builder LocalComponents");
        return owner_;
    }
    static void increment(const std::shared_ptr<Owner>& owner, const Key& key) {
        owner->state.update([&](auto& model) {
            auto& count = model.cells.at(key).count;
            if (count == std::numeric_limits<std::int64_t>::max()) throw std::overflow_error("Builder local counter overflow");
            ++count;
        });
    }
public:
    View view;
    class Handle {
        std::weak_ptr<Owner> owner_;
        View::Handle native_;
        Key key_;
        std::int64_t generation_;
        friend class LocalComponents;
        Handle(std::weak_ptr<Owner> owner, View::Handle native, Key key, std::int64_t generation)
            : owner_(std::move(owner)), native_(std::move(native)), key_(std::move(key)), generation_(generation) {}
    public:
        bool send(const pc::Value& value = {}) const {
            auto owner = owner_.lock();
            if (!owner) return false;
            const auto& cells = owner->state.get().cells; auto found = cells.find(key_);
            if (found == cells.end() || found->second.generation != generation_) return false;
            return native_.send(value);
        }
    };
    explicit LocalComponents(std::vector<local_input::Prop> props = local_input::items()) : owner_(std::make_shared<Owner>(std::move(props))),
        view([owner = owner_] {
            const auto& model = owner->state.get(); auto root = element("local.root", "canvas");
            for (const std::string scope : {"left", "right"}) {
                const int x = scope == "left" ? 24 : 744; int index = 0;
                for (const auto& prop : model.props) {
                    const Key key{scope, prop.id}; const auto count = model.cells.at(key).count;
                    const auto prefix = "local." + scope;
                    root.add(element(prefix + ".counter." + prop.id, "metric").label(prop.title + ": " + std::to_string(count))
                        .bind(count).at(x, 100 + index * 100, 400, 56));
                    root.add(element(prefix + ".increment." + prop.id, "button").label("Increment").at(x + 416, 100 + index * 100, 140, 32)
                        .event([weak = std::weak_ptr<Owner>(owner), key](const pc::Value& value) {
                            (void)event_value<std::monostate>(value);
                            if (auto active = weak.lock()) increment(active, key);
                        }));
                    ++index;
                }
            }
            return Tree{std::move(root), theme(true)};
        }) { view.watch(owner_->state); }
    LocalComponents(const LocalComponents&) = delete;
    LocalComponents& operator=(const LocalComponents&) = delete;
    LocalComponents(LocalComponents&&) noexcept = default;
    LocalComponents& operator=(LocalComponents&&) noexcept = default;
    void reset(const std::string& scope, const std::string& key) {
        owner()->state.update([&](auto& model) {
            auto& cell = model.cells.at({scope, key}); cell = {0, model.allocate()}; ++model.released;
        });
    }
    void mutate(const local_input::Event& event) {
        if (event.op == "reset" || event.op == "reject_missing") { reset(event.scope, event.key); return; }
        owner()->state.update([&](auto& model) {
            auto found = std::find_if(model.props.begin(), model.props.end(), [&](const auto& prop) { return prop.id == event.key; });
            if (event.op == "insert" || event.op == "reject_duplicate") {
                if (event.index < 0 || static_cast<std::size_t>(event.index) > model.props.size()) throw std::invalid_argument("Builder local insertion index");
                model.props.insert(model.props.begin() + event.index, {event.key, event.title});
            } else if (event.op == "erase" || event.op == "rename") {
                if (found == model.props.end()) throw std::invalid_argument("Missing Builder local prop");
                if (event.op == "erase") model.props.erase(found); else found->title = event.title;
            } else if (event.op == "reverse") std::reverse(model.props.begin(), model.props.end());
            else if (event.op == "clear") model.props.clear();
            else throw std::invalid_argument("Unknown Builder local mutation");
            model.reconcile();
        });
    }
    Handle handle(const std::string& scope, const std::string& key) {
        const auto& active = owner(); const auto found = active->state.get().cells.find({scope, key});
        const auto generation = found == active->state.get().cells.end() ? 0 : found->second.generation;
        return Handle(active, view.handle("local." + scope + ".increment." + key), {scope, key}, generation);
    }
    std::vector<local_input::Prop> props() const { return owner()->state.get().props; }
    std::vector<local_input::Cell> cells() const {
        std::vector<local_input::Cell> result; const auto& model = owner()->state.get();
        for (const std::string scope : {"left", "right"}) for (const auto& prop : model.props) {
            const auto& cell = model.cells.at({scope, prop.id}); result.push_back({scope, prop.id, cell.count, cell.generation});
        }
        return result;
    }
    std::array<std::int64_t, 3> stats() const {
        const auto& model = owner()->state.get(); return {model.created, model.released, static_cast<std::int64_t>(model.cells.size())};
    }
    pc::Frame frame(int sequence, std::string event) { return view.frame("local_state", sequence, std::move(event), 1440, 900); }
};
}
