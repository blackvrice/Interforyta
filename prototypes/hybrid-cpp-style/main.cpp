#include "app.hpp"
#include <iostream>

namespace h = graphics_ui::hybrid;
namespace pc = graphics_ui::prototype_contract;
namespace input = authoring_input;
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
int main(int argc, char** argv) try {
    const auto path = argc == 1 ? h::default_style_path()
        : argc == 3 && std::string_view(argv[1]) == "--style" ? std::filesystem::path(argv[2]) : throw std::invalid_argument("usage: hybrid [--style file.gstyle]");
    auto styles = h::styles(path); auto settings = h::settings_view(styles); auto dashboard = h::dashboard_view(styles);
    pc::Trace trace; trace.candidate = "hybrid-cpp-style"; trace.fixture_sha256 = input::fixture_sha256;
    int sequence = 0;
    const auto capture_settings = [&](std::string event) {
        auto frame = settings.frame(sequence++, std::move(event));
        const auto& model = settings.model();
        for (const auto& node : frame.nodes) {
            if (node.id == "settings.volume") require(node.value == pc::Value{std::int64_t(model.volume)}, "Hybrid live volume mismatch");
            if (node.id == "settings.username") require(node.value == pc::Value{model.username}, "Hybrid live username mismatch");
            if (node.id == "settings.save") require(node.value == pc::Value{std::int64_t(model.saves)}, "Hybrid live Save mismatch");
        }
        trace.frames.push_back(std::move(frame));
    };
    capture_settings("initial");
    for (const auto& event : input::settings_events()) {
        const auto id = event.action == "save" ? "settings.save" : "settings." + event.action.substr(4);
        require(settings.handle(id).send(event.value) == (event.action != "save" || event.accepted), "Hybrid input acceptance mismatch");
        capture_settings(event.action);
    }
    const auto& final = settings.model();
    require(final.volume == input::expected_volume && final.notifications == input::expected_notifications && final.language == input::expected_language
        && final.username == input::expected_username && final.dark == input::expected_dark && final.saves == input::expected_save_count, "Hybrid final Settings mismatch");
    sequence = 0;
    const auto capture_dashboard = [&](std::string event) {
        auto frame = dashboard.frame(sequence++, std::move(event)); const auto& model = dashboard.model(); std::size_t count = 0;
        for (const auto& node : frame.nodes) if (node.role == "metric") {
            auto found = std::find_if(model.cards.begin(), model.cards.end(), [&](const auto& card) { return node.id == "dashboard.card." + card.id; });
            require(found != model.cards.end() && node.value == pc::Value{std::int64_t(found->value)}, "Hybrid live card mismatch"); ++count;
        }
        require(count == (model.status == "ready" ? model.cards.size() : 0), "Hybrid conditional mismatch"); trace.frames.push_back(std::move(frame));
    };
    capture_dashboard("initial");
    for (auto event : input::dashboard_events) {
        if (event == "retry") require(dashboard.handle("dashboard.retry").send(), "Hybrid Retry rejected");
        else if (event == "update_latency") require(dashboard.handle(std::string(input::change_button_id)).send(), "Hybrid Latency update rejected");
        else dashboard.mutate([&](auto& model) { h::dashboard_event(model, event); });
        capture_dashboard(std::string(event));
    }
    require(settings.frames() + dashboard.frames() == input::expected_frames, "Hybrid executed frame count differs");
    pc::write_trace(std::cout, trace);
    std::cerr << "{\"hybrid_execution\":{\"mode\":\"hybrid-cpp-style\",\"frames\":" << settings.frames() + dashboard.frames()
              << ",\"style_revision\":" << styles->revision() << ",\"style_load_attempts\":" << styles->attempts() << ",\"style_load_successes\":" << styles->successes() << "}}\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
