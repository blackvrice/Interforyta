#pragma once
#include "app.hpp"
#include "dynamic_input.hpp"

namespace graphics_ui::hybrid {
struct DynamicModel {
    std::vector<dynamic_input::Card> cards;
    void validate() const {
        // Two fixed nodes plus a metric/button pair per row, within the engine's 4096-node limit.
        if (cards.size() > 2047) throw std::invalid_argument("Hybrid dynamic row limit");
        std::set<std::string> ids;
        for (const auto& card : cards) {
            if (card.id.empty() || card.id.size() > 256 || !ids.insert(card.id).second || card.value < 0)
                throw std::invalid_argument("Invalid Hybrid dynamic card");
            (void)research::utf8_length(card.id); (void)research::utf8_length(card.title);
        }
    }
    void increment(const std::string& key) {
        auto found = std::find_if(cards.begin(), cards.end(), [&](const auto& card) { return card.id == key; });
        if (found == cards.end()) throw std::invalid_argument("Missing Hybrid dynamic increment ID");
        if (found->value == std::numeric_limits<int>::max()) throw std::overflow_error("Hybrid dynamic increment overflow");
        ++found->value;
    }
    void edit(const dynamic_input::Event& event) {
        auto found = std::find_if(cards.begin(), cards.end(), [&](const auto& card) { return card.id == event.key; });
        if (event.op == "insert") {
            if (found != cards.end() || event.index < 0 || static_cast<std::size_t>(event.index) > cards.size()) throw std::invalid_argument("Invalid Hybrid dynamic insert");
            cards.insert(cards.begin() + event.index, {event.key, event.title, event.value});
        } else if (event.op == "erase") {
            if (found == cards.end()) throw std::invalid_argument("Missing Hybrid dynamic erase ID");
            cards.erase(found);
        } else if (event.op == "reverse") std::reverse(cards.begin(), cards.end());
        else if (event.op == "clear") cards.clear();
        else throw std::invalid_argument("Unknown Hybrid dynamic mutation");
    }
};
#ifdef GUI_MODEL_COPY_COUNTS
}
namespace graphics_ui::transaction_probe {
template<> struct PayloadTraits<hybrid::DynamicModel> {
    static Payload describe(const hybrid::DynamicModel& model) { return {true, model.cards.size(), model.cards.size() * 3, 0}; }
};
}
namespace graphics_ui::hybrid {
#endif
inline std::vector<Widget<DynamicModel>> dynamic_row(const dynamic_input::Card& card, int index, const Sheet& style) {
    const int y = style.metric("dynamic_row_y") + index * style.metric("dynamic_row_pitch");
    auto increment = widget<DynamicModel>("dynamic.increment." + card.id, "button", {style.metric("dynamic_button_x"), y, style.metric("dynamic_button_width"), style.metric("line_height")},
        "Increment", {}, true, [key = card.id](DynamicModel& model, const pc::Value& value) {
            (void)input_value<std::monostate>(value); model.increment(key);
        });
#ifdef GUI_HYBRID_INPUT_STUDY
    increment = typed_input<std::monostate>(std::move(increment));
#endif
    return {widget<DynamicModel>("dynamic.card." + card.id, "metric", {style.metric("margin"), y, style.metric("dynamic_row_width"), style.metric("dynamic_row_height")},
                card.title + ": " + std::to_string(card.value), std::int64_t(card.value)),
            std::move(increment)};
}
inline Description<DynamicModel> dynamic_description(const DynamicModel& model, const Sheet& style) {
    Description<DynamicModel> result{"dashboard", 1440, 900, true, {}}; auto& out = result.widgets;
    out.push_back(widget<DynamicModel>("dynamic.root", "canvas", {0, 0, result.width, result.height}));
    out.push_back(widget<DynamicModel>("dynamic.title", "label", {style.metric("margin"), style.metric("margin"), style.metric("dynamic_title_width"), style.metric("line_height")}, "Dynamic cards"));
    int index = 0;
    for (const auto& card : model.cards) for (auto& item : dynamic_row(card, index++, style)) out.push_back(std::move(item));
    return result;
}
inline void validate_dynamic_style(const Sheet& sheet) {
    for (const auto& [name, positive] : dynamic_metric_names) {
        (void)positive; if (!sheet.layout.contains(name)) throw std::invalid_argument("missing dynamic layout." + name);
    }
    DynamicModel model{dynamic_input::cards()}; model.validate(); validate_description(dynamic_description(model, sheet));
    // Preflight each structural shape in the registered domain sequence, including empty and reinserted lists.
    for (const auto& event : dynamic_input::events()) if (event.op == "insert" || event.op == "erase" || event.op == "reverse" || event.op == "clear") {
        model.edit(event); model.validate(); validate_description(dynamic_description(model, sheet));
    }
}
class DynamicList {
    std::shared_ptr<Styles> styles_;
public:
    View<DynamicModel> view;
    explicit DynamicList(std::vector<dynamic_input::Card> cards = dynamic_input::cards(), const std::filesystem::path& path = GUI_HYBRID_DYNAMIC_STYLE)
        : styles_(std::make_shared<Styles>(path, validate_dynamic_style)), view(DynamicModel{std::move(cards)}, styles_, dynamic_description) {}
    void mutate(const dynamic_input::Event& event) { view.mutate([&](auto& model) { model.edit(event); }); }
    void invalid_increment() { view.mutate([](auto& model) { model.increment("absent"); }); }
#ifdef GUI_MODEL_COPY_STUDY
    void probe_reject_after_write() {
        view.mutate([](auto& model) { ++model.cards.back().value; throw std::runtime_error("Probe partial-write rejection"); });
    }
#endif
    pc::Frame frame(int sequence, std::string event) { return view.frame(sequence, std::move(event)); }
    auto handle(std::string id) { return view.handle(std::move(id)); }
    std::vector<dynamic_input::Card> cards() const { return view.model().cards; }
    Styles& style() const { if (!styles_) throw std::logic_error("Moved-from Hybrid DynamicList"); return *styles_; }
};
}
