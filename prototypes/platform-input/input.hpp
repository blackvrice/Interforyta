#pragma once

#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace graphics_ui::platform_input {

struct Rect {
    int x{}, y{}, width{}, height{};
    auto operator<=>(const Rect&) const = default;
    bool contains(int px, int py) const;
};
enum class Role { window, group, button, edit, label };
struct Node {
    int id{}, parent{};
    Role role{};
    Rect bounds;
    std::u16string name, value;
    bool visible = true, enabled = true, focusable{}, capture_on_press{};
};
struct Element {
    std::uint64_t owner{};
    unsigned generation{};
    int id{};
    auto operator<=>(const Element&) const = default;
};
struct Semantic {
    Element element;
    int parent{};
    Role role{};
    Rect bounds;
    std::u16string name;
    std::optional<std::u16string> value;
    bool enabled{}, focusable{}, focused{};
};
enum class Event { press, move, release, key };
enum class Phase { capture, target, bubble };
struct Visit {
    Event event{};
    Phase phase{};
    int receiver{}, target{}, x{}, y{}, key{};
    auto operator<=>(const Visit&) const = default;
};
struct ImeTicket {
    Element target;
    std::uint64_t serial{};
    auto operator<=>(const ImeTicket&) const = default;
};
struct Composition {
    ImeTicket ticket;
    std::u16string pending;
};

bool valid_text(std::u16string_view text);

class Input {
    struct Entry {
        Element token;
        Rect bounds;
        bool visible{}, enabled{};
        std::size_t index{};
    };
    const std::uint64_t owner_;
    unsigned next_generation_{};
    std::uint64_t next_composition_{};
    std::vector<Node> nodes_;
    std::map<int, Entry> entries_;
    std::vector<int> preorder_;
    std::optional<Element> focus_, capture_;
    std::optional<Composition> composition_;
    bool active_{};
    std::vector<Visit> route_;

    bool eligible(Element token, bool focus) const;
    bool set_focus(std::optional<Element> token);
    bool append(Element token, std::u16string_view text);
    void route(Event event, int target, int x, int y, int key);

public:
    Input();
    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;
    void replace(std::vector<Node> nodes);
    const std::vector<Node>& nodes() const { return nodes_; }
    const std::vector<Visit>& last_route() const { return route_; }
    std::vector<Semantic> semantics() const;
    std::optional<Element> focus() const { return focus_; }
    std::optional<Element> capture() const { return capture_; }
    const std::optional<Composition>& composition() const { return composition_; }
    void activate(bool active);
    bool focus(int id);
    bool tab(bool backwards);
    bool pointer(Event event, int x, int y);
    bool key(int key);
    void capture_lost() { capture_.reset(); }
    void cancel_mode() { capture_lost(); composition_.reset(); }
    std::optional<ImeTicket> start();
    bool update(ImeTicket ticket, std::u16string_view text);
    bool commit(ImeTicket ticket, std::u16string_view text);
    bool end(ImeTicket ticket);
    bool type(std::u16string_view text);
};

} // namespace graphics_ui::platform_input
