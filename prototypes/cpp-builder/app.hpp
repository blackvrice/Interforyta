#pragma once
#include "engine.hpp"
#include "authoring_input.hpp"

namespace graphics_ui::cpp_builder {
namespace input = ::authoring_input;
inline Theme theme(bool dark) {
    const auto& colors = dark ? input::dark : input::light;
    return {colors.at("background"), colors.at("surface"), colors.at("text"), colors.at("accent"), colors.at("error")};
}
template<class T> const T& event_value(const pc::Value& value) {
    if (auto typed = std::get_if<T>(&value)) return *typed;
    throw std::invalid_argument("Builder event value has wrong type");
}
struct Settings {
    int volume = input::initial_volume;
    bool notifications = input::initial_notifications;
    std::string language = std::string(input::initial_language), username = std::string(input::initial_username);
    bool dark = input::initial_dark;
    int saves = input::initial_save_count;
    bool valid() const {
        try { const auto count = research::utf8_length(username); return count >= 1 && count <= 32 && volume >= 0 && volume <= 100; }
        catch (const std::invalid_argument&) { return false; }
    }
};

inline Element setting_control(std::string id, std::string role, std::string label, pc::Value value,
                               int index, std::function<void(const pc::Value&)> callback) {
    std::string text = std::visit([](const auto& item) -> std::string {
        using T = std::decay_t<decltype(item)>;
        if constexpr (std::is_same_v<T, bool>) return item ? "true" : "false";
        else if constexpr (std::is_same_v<T, std::string>) return item;
        else if constexpr (std::is_same_v<T, std::monostate>) return {};
        else return std::to_string(item);
    }, value);
    return element("settings." + id, std::move(role)).label(label + ": " + text).bind(std::move(value))
        .stretch(input::settings_margin, input::settings_first_control_y + index * input::settings_control_pitch, input::control_height)
        .event(std::move(callback));
}
inline View settings_view(State<Settings> state) {
    View view([state] {
        const auto& model = state.get();
        auto root = element("settings.root", "canvas");
        root.add(element("settings.title", "label").label("Settings").stretch(input::settings_margin, 24, 32));
        root.add(setting_control("volume", "slider", "Volume", std::int64_t(model.volume), 0, [state](const pc::Value& value) mutable {
            auto number = event_value<std::int64_t>(value);
            if (number < 0 || number > 100) throw std::invalid_argument("Builder volume out of range");
            state.update([&](Settings& model) { model.volume = static_cast<int>(number); });
        }));
        root.add(setting_control("notifications", "toggle", "Notifications", model.notifications, 1, [state](const pc::Value& value) mutable {
            state.update([&](Settings& model) { model.notifications = event_value<bool>(value); });
        }));
        root.add(setting_control("language", "combo", "Language", model.language, 2, [state](const pc::Value& value) mutable {
            const auto& language = event_value<std::string>(value);
            if (language != "English" && language != "한국어" && language != "日本語") throw std::invalid_argument("Unknown builder language");
            state.update([&](Settings& model) { model.language = language; });
        }));
        root.add(setting_control("username", "input", "Username", model.username, 3, [state](const pc::Value& value) mutable {
            const auto& username = event_value<std::string>(value);
            (void)research::utf8_length(username);
            state.update([&](Settings& model) { model.username = username; });
        }));
        root.add(setting_control("dark", "toggle", "Dark theme", model.dark, 4, [state](const pc::Value& value) mutable {
            state.update([&](Settings& model) { model.dark = event_value<bool>(value); });
        }));
        root.add(element("settings.save", "button").label("Save").bind(std::int64_t(model.saves)).enable(model.valid())
            .at(input::settings_margin, 360, 160, 32).event([state](const pc::Value& value) mutable {
                (void)event_value<std::monostate>(value);
                state.update([](Settings& model) { if (model.valid()) ++model.saves; });
            }));
        root.add(when(!model.valid(), [] {
            return element("settings.validation", "error").label("Username must contain 1 to 32 characters")
                .stretch(input::settings_margin, 416, 32);
        }));
        return Tree{std::move(root), theme(model.dark)};
    });
    view.watch(state);
    return view;
}

struct Dashboard {
    std::string status = "loading";
    bool dark = true;
    int width = input::dashboard_width;
    std::vector<input::Card> cards = [] {
        auto result = input::cards();
        if (input::component_change) result.push_back({std::string(input::change_card_id), std::string(input::change_card_title), input::change_card_initial_value});
        return result;
    }();
};
inline Element metric_card(const input::Card& card, int index, int columns) {
    const auto separator = input::component_change ? std::string(input::change_label_separator) : std::string(": ");
    return element("dashboard.card." + card.id, "metric").label(card.title + separator + std::to_string(card.value))
        .bind(std::int64_t(card.value)).grid(index, columns, input::dashboard_margin, input::dashboard_card_top,
                                          input::component_change ? input::change_gap : input::dashboard_gap, input::dashboard_card_height);
}
inline View dashboard_view(State<Dashboard> state) {
    View view([state] {
        const auto& model = state.get();
        if (model.status != "loading" && model.status != "ready" && model.status != "error")
            throw std::invalid_argument("Unknown builder Dashboard state");
        auto root = element("dashboard.root", "canvas").bind(model.dark);
        auto title = model.status;
        title[0] = static_cast<char>(title[0] - 'a' + 'A');
        root.add(element("dashboard.status", "label").label(title).bind(model.status).stretch(input::dashboard_margin, 24, 32));
        if (model.status == "ready") root.add(repeat(model.cards, [&](const input::Card& card, int index) {
            const int wide = input::component_change ? input::change_wide_columns : 3;
            const int narrow = input::component_change ? input::change_narrow_columns : 1;
            return metric_card(card, index, model.width >= input::breakpoint ? wide : narrow);
        }));
        if (input::component_change && model.status == "ready") {
            root.add(element(std::string(input::change_button_id), "button").label(std::string(input::change_button_text))
                .at(input::change_button_x, input::change_button_y, input::change_button_width, input::change_button_height)
                .event([state](const pc::Value& value) mutable {
                    (void)event_value<std::monostate>(value);
                    state.update([](Dashboard& model) {
                        auto found = std::find_if(model.cards.begin(), model.cards.end(), [](const auto& card) { return card.id == input::change_card_id; });
                        if (found == model.cards.end()) throw std::invalid_argument("Missing Builder Latency card");
                        found->value = input::change_card_updated_value;
                    });
                }));
        }
        if (model.status == "error") {
            root.add(element("dashboard.error", "error").label(std::string(input::connection_error)).stretch(input::dashboard_margin, 100, 32));
            root.add(element("dashboard.retry", "button").label("Retry").at(input::dashboard_margin, 156, 160, 32)
                .event([state](const pc::Value& value) mutable {
                    (void)event_value<std::monostate>(value);
                    state.update([](Dashboard& model) { model.status = "ready"; });
                }));
        }
        return Tree{std::move(root), theme(model.dark)};
    });
    view.watch(state);
    return view;
}
} // namespace graphics_ui::cpp_builder
