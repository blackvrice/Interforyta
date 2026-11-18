#pragma once
#include "engine.hpp"
#include "authoring_input.hpp"

namespace graphics_ui::hybrid {
namespace input = ::authoring_input;
struct Settings {
    int volume = input::initial_volume;
    bool notifications = input::initial_notifications, dark = input::initial_dark;
    std::string language = std::string(input::initial_language), username = std::string(input::initial_username);
    int saves = input::initial_save_count;
    bool valid_username() const { const auto n = research::utf8_length(username); return n > 0 && n <= 32; }
    void validate() const {
        if (volume < 0 || volume > 100 || saves < 0 || (language != "English" && language != "한국어" && language != "日本語")) throw std::invalid_argument("Invalid Hybrid Settings model");
        (void)research::utf8_length(username);
    }
};
struct Dashboard {
    std::vector<input::Card> cards = input::cards();
    std::string status = "loading";
    bool dark = true;
    int width = input::dashboard_width;
    Dashboard() {
        if constexpr (input::component_change) cards.push_back({std::string(input::change_card_id), std::string(input::change_card_title), input::change_card_initial_value});
    }
    void validate() const {
        if (width <= 0 || width > 1048576 || (status != "loading" && status != "ready" && status != "error")) throw std::invalid_argument("Invalid Hybrid Dashboard model");
        std::set<std::string> ids;
        for (const auto& card : cards) if (card.id.empty() || !ids.insert(card.id).second || card.value < 0) throw std::invalid_argument("Invalid Hybrid card");
    }
};
template<class Model> Widget<Model> widget(std::string id, std::string role, pc::Rect rect, std::string text = {}, pc::Value value = {}, bool enabled = true,
                                          std::function<void(Model&, const pc::Value&)> input = {}) {
    return {{std::move(id), std::move(role), rect, std::move(text), std::move(value), enabled}, std::move(input)
#ifdef GUI_HYBRID_INPUT_STUDY
        , {}
#endif
    };
}
inline Widget<Settings> setting_field(const Sheet& style, std::string field, std::string role, std::string label, pc::Value value, int index,
                                     std::function<void(Settings&, const pc::Value&)> input) {
    const auto text = std::visit([](const auto& value) -> std::string {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, std::string>) return value;
        else if constexpr (std::is_same_v<T, bool>) return value ? "true" : "false";
        else if constexpr (std::is_same_v<T, std::monostate>) return {};
        else return std::to_string(value);
    }, value);
    const int margin = style.metric("margin");
    return widget<Settings>("settings." + field, std::move(role), {margin, style.metric("settings_control_y") + index * style.metric("settings_pitch"),
        input::settings_width - 2 * margin, style.metric("line_height")}, label + ": " + text, std::move(value), true, std::move(input));
}
inline Description<Settings> settings_description(const Settings& model, const Sheet& style) {
    const int margin = style.metric("margin"), line = style.metric("line_height");
    Description<Settings> result{"settings", input::settings_width, input::settings_height, model.dark, {}}; auto& out = result.widgets;
    out.push_back(widget<Settings>("settings.root", "canvas", {0, 0, result.width, result.height}));
    out.push_back(widget<Settings>("settings.title", "label", {margin, style.metric("settings_title_y"), result.width - 2 * margin, line}, "Settings"));
    out.push_back(setting_field(style, "volume", "slider", "Volume", std::int64_t(model.volume), 0, [](auto& model, const auto& value) {
        auto n = input_value<std::int64_t>(value); if (n < 0 || n > 100) throw std::invalid_argument("Hybrid volume range"); model.volume = static_cast<int>(n);
    }));
    out.push_back(setting_field(style, "notifications", "toggle", "Notifications", model.notifications, 1, [](auto& model, const auto& value) { model.notifications = input_value<bool>(value); }));
    out.push_back(setting_field(style, "language", "combo", "Language", model.language, 2, [](auto& model, const auto& value) { model.language = input_value<std::string>(value); }));
    out.push_back(setting_field(style, "username", "input", "Username", model.username, 3, [](auto& model, const auto& value) { model.username = input_value<std::string>(value); }));
    out.push_back(setting_field(style, "dark", "toggle", "Dark theme", model.dark, 4, [](auto& model, const auto& value) { model.dark = input_value<bool>(value); }));
    out.push_back(widget<Settings>("settings.save", "button", {margin, style.metric("settings_save_y"), style.metric("settings_save_width"), line}, "Save", std::int64_t(model.saves), model.valid_username(),
        [](auto& model, const auto& value) { (void)input_value<std::monostate>(value); if (model.saves == std::numeric_limits<int>::max()) throw std::overflow_error("Hybrid Save overflow"); ++model.saves; }));
    if (!model.valid_username()) out.push_back(widget<Settings>("settings.validation", "error", {margin, style.metric("settings_error_y"), result.width - 2 * margin, line}, "Username must contain 1 to 32 characters"));
    return result;
}
inline Widget<Dashboard> metric_card(const input::Card& card, int index, int width, const Sheet& style) {
    const int columns = style.metric(width >= style.metric("dashboard_breakpoint") ? "dashboard_columns" : "dashboard_narrow_columns");
    const int margin = style.metric("margin"), gap = style.metric("dashboard_gap"), height = style.metric("dashboard_card_height");
    const int cell = (width - 2 * margin - (columns - 1) * gap) / columns;
    return widget<Dashboard>("dashboard.card." + card.id, "metric", {margin + index % columns * (cell + gap), style.metric("dashboard_card_y") + index / columns * (height + gap), cell, height},
        std::string("Metric • ") + card.title + (input::component_change ? std::string(input::change_label_separator) : ": ") + std::to_string(card.missing_metric), std::int64_t(card.value));
}
inline Description<Dashboard> dashboard_description(const Dashboard& model, const Sheet& style) {
    const int margin = style.metric("margin"), line = style.metric("line_height");
    Description<Dashboard> result{"dashboard", model.width, input::dashboard_height, model.dark, {}}; auto& out = result.widgets;
    out.push_back(widget<Dashboard>("dashboard.root", "canvas", {0, 0, model.width, result.height}, {}, model.dark));
    auto status = model.status; status[0] = static_cast<char>(status[0] - 'a' + 'A');
    out.push_back(widget<Dashboard>("dashboard.status", "label", {margin, style.metric("dashboard_status_y"), model.width - 2 * margin, line}, status, model.status));
    if (model.status == "ready") { int index = 0; for (const auto& card : model.cards) out.push_back(metric_card(card, index++, model.width, style)); }
    if constexpr (input::component_change) {
        if (model.status == "ready") out.push_back(widget<Dashboard>(std::string(input::change_button_id), "button",
            {style.metric("dashboard_update_x"), style.metric("dashboard_update_y"), style.metric("dashboard_update_width"), style.metric("dashboard_update_height")},
            std::string("Apply change"), {}, true, [](auto& model, const auto& value) {
                (void)input_value<std::monostate>(value);
                auto found = std::find_if(model.cards.begin(), model.cards.end(), [](const auto& card) { return card.id == input::change_card_id; });
                if (found == model.cards.end()) throw std::invalid_argument("Missing Hybrid Latency card");
                found->value = input::change_card_updated_value;
            }));
    }
    if (model.status == "error") {
        out.push_back(widget<Dashboard>("dashboard.error", "error", {margin, style.metric("dashboard_error_y"), model.width - 2 * margin, line}, std::string(input::connection_error)));
        out.push_back(widget<Dashboard>("dashboard.retry", "button", {margin, style.metric("dashboard_retry_y"), style.metric("dashboard_retry_width"), line}, "Retry", {}, true,
            [](auto& model, const auto& value) { (void)input_value<std::monostate>(value); model.status = "ready"; }));
    }
    return result;
}
inline void validate_style_layout(const Sheet& sheet) {
    if constexpr (input::component_change) for (const auto& [name, positive] : component_metric_names) {
        (void)positive; if (!sheet.layout.contains(name)) throw std::invalid_argument("missing C1 layout." + name);
    }
    Settings settings; validate_description(settings_description(settings, sheet)); settings.username.clear(); validate_description(settings_description(settings, sheet));
    Dashboard dashboard;
    for (const int width : {input::dashboard_width, input::dashboard_narrow_width}) for (const std::string status : {"loading", "ready", "error"}) {
        dashboard.width = width; dashboard.status = status; validate_description(dashboard_description(dashboard, sheet));
    }
}
inline auto styles(const std::filesystem::path& path) { return std::make_shared<Styles>(path, validate_style_layout); }
inline auto default_style_path() { return std::filesystem::path(input::component_change ? GUI_HYBRID_CHANGE_STYLE : GUI_HYBRID_DEFAULT_STYLE); }
inline auto settings_view(std::shared_ptr<Styles> style) { return View<Settings>(Settings{}, std::move(style), settings_description); }
inline auto dashboard_view(std::shared_ptr<Styles> style) { return View<Dashboard>(Dashboard{}, std::move(style), dashboard_description); }
inline void dashboard_event(Dashboard& model, std::string_view event) {
    if (event == "loading_to_ready") model.status = "ready";
    else if (event == "update_projects") {
        auto found = std::find_if(model.cards.begin(), model.cards.end(), [](const auto& card) { return card.id == "projects"; });
        if (found == model.cards.end() || found->value == std::numeric_limits<int>::max()) throw std::invalid_argument("Hybrid Projects update range");
        ++found->value;
    } else if (event == "reverse_cards") std::reverse(model.cards.begin(), model.cards.end());
    else if (event == "resize_800") model.width = input::dashboard_narrow_width;
    else if (event == "switch_light") model.dark = false;
    else if (event == "connection_error") model.status = "error";
    else throw std::invalid_argument("Unknown Hybrid Dashboard event");
}
}
