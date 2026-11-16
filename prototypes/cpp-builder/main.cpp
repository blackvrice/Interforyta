#include "app.hpp"
#include <iostream>

namespace cb = graphics_ui::cpp_builder;
namespace pc = graphics_ui::prototype_contract;
namespace input = authoring_input;
void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
void check_settings(const cb::Settings& model, const pc::Frame& frame) {
    const auto value = [&](std::string_view id) -> const pc::Value& {
        const auto found = std::find_if(frame.nodes.begin(), frame.nodes.end(), [&](const pc::Node& node) { return node.id == id; });
        if (found == frame.nodes.end()) throw std::runtime_error("Missing builder Settings observation");
        return found->value;
    };
    require(std::get<std::int64_t>(value("settings.volume")) == model.volume, "Stale builder volume");
    require(std::get<bool>(value("settings.notifications")) == model.notifications, "Stale builder notifications");
    require(std::get<std::string>(value("settings.language")) == model.language, "Stale builder language");
    require(std::get<std::string>(value("settings.username")) == model.username, "Stale builder username");
    require(std::get<bool>(value("settings.dark")) == model.dark, "Stale builder theme");
    require(std::get<std::int64_t>(value("settings.save")) == model.saves, "Stale builder saves");
}
int main(int argc, char**) try {
    if (argc != 1) throw std::invalid_argument("Builder takes no oracle or recording input");
    pc::Trace trace;
    trace.candidate = "cpp-builder";
    trace.fixture_sha256 = input::fixture_sha256;
    cb::State<cb::Settings> settings(cb::Settings{});
    auto view = cb::settings_view(settings);
    int sequence = 0;
    const auto capture_settings = [&](std::string event) {
        auto frame = view.frame("settings", sequence++, std::move(event), input::settings_width, input::settings_height);
        check_settings(settings.get(), frame);
        trace.frames.push_back(std::move(frame));
    };
    capture_settings("initial");
    for (const auto& event : input::settings_events()) {
        const auto id = event.action == "save" ? "settings.save" : "settings." + event.action.substr(4);
        bool sent = view.handle(id).send(event.value);
        require(sent == (event.action != "save" || event.accepted), "Builder input/Save acceptance differs");
        capture_settings(event.action);
    }
    const auto& final = settings.get();
    require(final.volume == input::expected_volume && final.notifications == input::expected_notifications
        && final.language == input::expected_language && final.username == input::expected_username
        && final.dark == input::expected_dark && final.saves == input::expected_save_count, "Builder final model differs");
    cb::State<cb::Dashboard> dashboard(cb::Dashboard{});
    auto dashboard_ui = cb::dashboard_view(dashboard);
    sequence = 0;
    const auto capture_dashboard = [&](std::string event) {
        const auto& model = dashboard.get();
        auto frame = dashboard_ui.frame("dashboard", sequence++, std::move(event), model.width, input::dashboard_height);
        std::size_t observed = 0;
        for (const auto& node : frame.nodes) if (node.role == "metric") {
            auto card = std::find_if(model.cards.begin(), model.cards.end(), [&](const input::Card& card) { return node.id == "dashboard.card." + card.id; });
            require(card != model.cards.end() && std::get<std::int64_t>(node.value) == card->value, "Builder card not bound to live model");
            ++observed;
        }
        require(observed == (model.status == "ready" ? model.cards.size() : 0), "Builder conditional card count differs");
        trace.frames.push_back(std::move(frame));
    };
    capture_dashboard("initial");
    for (auto event : input::dashboard_events) {
        if (event == "retry") require(dashboard_ui.handle("dashboard.retry").send(), "Builder Retry not delivered");
        else if (event == "update_latency") require(dashboard_ui.handle(std::string(input::change_button_id)).send(), "Builder Latency update not delivered");
        else dashboard.update([&](cb::Dashboard& model) {
            if (event == "loading_to_ready") model.status = "ready";
            else if (event == "update_projects") {
                auto card = std::find_if(model.cards.begin(), model.cards.end(), [](const input::Card& card) { return card.id == "projects"; });
                if (card == model.cards.end()) throw std::runtime_error("Missing builder Projects model");
                ++card->value;
            }
            else if (event == "reverse_cards") std::reverse(model.cards.begin(), model.cards.end());
            else if (event == "resize_800") model.width = input::dashboard_narrow_width;
            else if (event == "switch_light") model.dark = false;
            else if (event == "connection_error") model.status = "error";
            else throw std::invalid_argument("Unknown builder Dashboard event");
        });
        capture_dashboard(std::string(event));
    }
    pc::write_trace(std::cout, trace);
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
