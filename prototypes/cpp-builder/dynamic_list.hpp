#pragma once
#include "app.hpp"
#include "dynamic_input.hpp"
#include <limits>
#ifdef GUI_MODEL_COPY_COUNTS
namespace graphics_ui::transaction_probe {
template<> struct PayloadTraits<std::vector<dynamic_input::Card>> {
    static Payload describe(const std::vector<dynamic_input::Card>& cards) { return {true, cards.size(), cards.size() * 3, 0}; }
};
}
#endif

namespace graphics_ui::cpp_builder {
class DynamicList {
    State<std::vector<dynamic_input::Card>> state_;
    static void edit(std::vector<dynamic_input::Card>& cards, const dynamic_input::Event& event) {
        auto found = std::find_if(cards.begin(), cards.end(), [&](const auto& card) { return card.id == event.key; });
        if (event.op == "insert") {
            if (found != cards.end() || event.key.empty() || event.value < 0 || event.index < 0 || static_cast<std::size_t>(event.index) > cards.size())
                throw std::invalid_argument("Invalid Builder insert");
            cards.insert(cards.begin() + event.index, {event.key, event.title, event.value});
        } else if (event.op == "erase") {
            if (found == cards.end()) throw std::invalid_argument("Missing Builder erase ID");
            cards.erase(found);
        } else if (event.op == "reverse") std::reverse(cards.begin(), cards.end());
        else if (event.op == "clear") cards.clear();
        else throw std::invalid_argument("Unknown Builder mutation");
    }
    static void increment(State<std::vector<dynamic_input::Card>> state, const std::string& key) {
        state.update([&](auto& cards) {
            auto found = std::find_if(cards.begin(), cards.end(), [&](const auto& card) { return card.id == key; });
            if (found == cards.end()) throw std::invalid_argument("Missing Builder increment ID");
            if (found->value < 0 || found->value == std::numeric_limits<int>::max()) throw std::overflow_error("Builder card increment range");
            ++found->value;
        });
    }
    static std::vector<Element> row(State<std::vector<dynamic_input::Card>> state, const dynamic_input::Card& card, int index) {
        return {element("dynamic.card." + card.id, "metric").label(card.title + ": " + std::to_string(card.value))
                    .bind(std::int64_t(card.value)).at(24, 100 + index * 100, 600, 56),
                element("dynamic.increment." + card.id, "button").label("Increment").at(660, 100 + index * 100, 140, 32)
                    .event([state, key = card.id](const pc::Value& value) mutable {
                        (void)event_value<std::monostate>(value); increment(state, key);
                    })};
    }
public:
    View view;
    explicit DynamicList(std::vector<dynamic_input::Card> cards = dynamic_input::cards()) : state_(std::move(cards)), view([state = state_] {
        auto root = element("dynamic.root", "canvas");
        root.add(element("dynamic.title", "label").label("Dynamic cards").at(24, 24, 1000, 32));
        int index = 0;
        for (const auto& card : state.get()) root.add(row(state, card, index++));
        return Tree{std::move(root), theme(true)};
    }) { view.watch(state_); }
    void mutate(const dynamic_input::Event& event) { state_.update([&](auto& cards) { edit(cards, event); }); }
    pc::Frame frame(int sequence, std::string event) { return view.frame("dashboard", sequence, std::move(event), 1440, 900); }
    auto handle(std::string id) { return view.handle(std::move(id)); }
    auto generation(std::string id) { return view.generation(id); }
    std::vector<dynamic_input::Card> cards() const { return state_.get(); }
    void invalid_increment() { increment(state_, "absent"); }
#ifdef GUI_MODEL_COPY_STUDY
    void probe_reject_after_write() {
        state_.update([](auto& cards) { ++cards.back().value; throw std::runtime_error("Probe partial-write rejection"); });
    }
#endif
};
}
