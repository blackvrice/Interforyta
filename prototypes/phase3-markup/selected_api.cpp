#include "host.hpp"
#include "editor_model.hpp"
#include "selected_api_views.hpp"
#include "../platform-input/input.hpp"

#include <windows.h>

namespace {
namespace platform = graphics_ui::platform_input;
using selected_api::dashboard_document;
using selected_api::editor_document;
using selected_api::settings_document;

const pc::Node& node(const pc::Frame& frame, std::string_view id) {
    const auto found = std::find_if(frame.nodes.begin(), frame.nodes.end(), [&](const auto& item) { return item.id == id; });
    if (found == frame.nodes.end()) throw std::logic_error("Missing selected API node " + std::string(id));
    return *found;
}

std::string utf8(std::u16string_view value) {
    const std::wstring wide(value.begin(), value.end());
    const auto length = static_cast<int>(wide.size());
    const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), length, nullptr, 0, nullptr, nullptr);
    require(bytes > 0, "Settings host could not size committed UTF-16");
    std::string converted(bytes, '\0');
    require(WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), length, converted.data(), bytes, nullptr, nullptr) == bytes,
            "Settings host could not convert committed UTF-16");
    return converted;
}

std::vector<pc::Frame> settings_input(dsl::Session settings) {
    constexpr auto edit_id = "settings.username";
    settings.act("set_username", std::string{});
    std::vector<pc::Frame> frames{settings.frame(0, "empty")};
    require(!settings.handle("settings.save").send(), "Invalid Settings allowed Save");

    const auto bounds = node(frames.front(), edit_id).bounds;
    const platform::Node root{1, 0, platform::Role::window, {0, 0, frames.front().width, frames.front().height}, u"Settings", {}};
    const platform::Node edit{2, 1, platform::Role::edit, {bounds.x, bounds.y, bounds.width, bounds.height},
                              u"Username", {}, true, true, true};
    platform::Input host;
    host.replace({root, edit});
    host.activate(true);
    require(host.pointer(platform::Event::press, bounds.x + 1, bounds.y + 1), "Settings input hit test failed");

    const auto begin = [&] {
        const auto ticket = host.start();
        require(ticket.has_value(), "Settings composition did not start");
        return *ticket;
    };
    const auto cancelled = begin();
    require(host.update(cancelled, u"한") && host.end(cancelled) && !host.commit(cancelled, u"한"),
            "Cancelled composition was accepted");

    const auto blurred = begin();
    host.activate(false);
    require(!host.commit(blurred, u"한") && !host.composition(), "Blurred composition survived");
    host.activate(true);
    require(host.focus(edit.id), "Settings input focus was not restored");
    const auto retired = begin();
    host.replace({root});
    host.replace({root, edit});
    require(host.focus(edit.id), "Recreated Settings input cannot focus");
    const auto current = begin();
    require(retired.target != current.target && !host.commit(retired, u"한"), "Old input generation accepted");
    require(!host.update(current, std::u16string(1, char16_t{0xd800})) && host.update(current, u"한"),
            "Settings composition accepted invalid UTF-16");
    frames.push_back(settings.frame(1, "composition_pending"));

    require(host.commit(current, u"한글🙂"), "Settings host rejected committed text");
    const auto committed = utf8(host.nodes().at(1).value);
    require(settings.handle(edit_id).send(committed), "Settings binding rejected committed text");
    frames.push_back(settings.frame(2, "commit"));
    const auto username = settings.handle(edit_id);
    try {
        (void)username.send(std::int64_t{3});
        throw std::logic_error("Settings binding accepted integer text");
    } catch (const dsl::Diagnostic& error) {
        require(error.code == "E_INPUT", "Settings wrong argument report differs");
    }
    require(settings.handle("settings.save").send(), "Settings rejected valid Save");
    frames.push_back(settings.frame(3, "save"));
    return frames;
}

dsl::Actions list_actions() {
    auto actions = dsl::dashboard_actions();
    const auto original = dsl::dashboard_environment().collections.at("cards").back();
    const auto id = std::get<std::string>(original.at("id"));
    require(id == input::change_card_id, "Dashboard registration requires the Latency card");
    actions.emplace("remove_card", dsl::Action{dsl::Type::null_value, [id](auto& env, const pc::Value&) {
        auto& cards = env.collections.at("cards");
        require(std::erase_if(cards, [&](const auto& card) { return card.at("id") == pc::Value{id}; }) == 1,
                "Dashboard removal expected one registered ID");
    }});
    actions.emplace("insert_card", dsl::Action{dsl::Type::null_value, [id, original](auto& env, const pc::Value&) {
        auto& cards = env.collections.at("cards");
        require(std::none_of(cards.begin(), cards.end(), [&](const auto& card) { return card.at("id") == pc::Value{id}; }),
                "Dashboard insertion would duplicate a registered ID");
        cards.push_back(original);
    }});
    return actions;
}

std::vector<pc::Frame> dashboard_edits(dsl::Session dashboard) {
    std::vector<pc::Frame> frames;
    const auto step = [&](const char* name) {
        dashboard.act(name);
        frames.push_back(dashboard.frame(static_cast<int>(frames.size()), name));
    };
    step("loading_to_ready");
    step("reverse_cards");
    step("remove_card");
    step("insert_card");
    step("resize_800");
    step("switch_light");
    return frames;
}

dsl::Environment editor_environment(dsl::Environment environment) {
    environment = editor_study::initial_environment(std::move(environment));
    environment.values["dock_left"] = false;
    environment.values["wide_viewport"] = false;
    environment.values["viewport_attached"] = true;
    return environment;
}

dsl::Actions dock_actions() {
    auto actions = editor_study::actions();
    for (const auto& [action, field] : {std::pair{"move_dock", "dock_left"},
                                       {"resize_viewport", "wide_viewport"}, {"toggle_viewport", "viewport_attached"}}) {
        actions.emplace(action, dsl::Action{dsl::Type::null_value, [field](auto& env, const pc::Value&) {
            auto& value = env.values.at(field);
            value = !std::get<bool>(value);
        }});
    }
    return actions;
}

std::vector<pc::Frame> editor_docking(dsl::Session editor) {
    std::vector<pc::Frame> frames{editor.frame(0, "initial")};
    for (const auto& [control, event] : {std::pair{"editor.select-camera", "select_camera"}, {"editor.dock", "move_dock"},
         {"editor.splitter", "resize_viewport"}, {"editor.viewport-toggle", "detach"}, {"editor.viewport-toggle", "reattach"}}) {
        require(editor.handle(control).send(), "Editor command rejected");
        frames.push_back(editor.frame(static_cast<int>(frames.size()), event));
    }
    return frames;
}
} // namespace

int main(int argc, char** argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--invalid-builder") {
        auto document = settings_document();
        const auto slider = std::find_if(document.statements.begin(), document.statements.end(),
            [](const auto& item) { return item.role == "slider"; });
        require(slider != document.statements.end(), "Settings invalid binding target missing");
        slider->properties.at("value").name = "username";
        dsl::Session invalid(std::move(document), dsl::settings_environment(), dsl::settings_actions());
        throw std::logic_error("Invalid Builder document was accepted");
    }
    const bool typed = argc == 3 && std::string_view(argv[1]) == "--builder";
    if (!typed && !(argc == 6 && std::string_view(argv[1]) == "--xml"))
        throw std::invalid_argument("Usage: gui_phase3_selected_api --builder colors.txt | --xml colors.txt settings.gui dashboard.gui editor.gui");

    auto settings = [&] {
        auto env = dsl::settings_environment();
        editor_study::apply_colors(env, argv[2]);
        if (typed) return dsl::Session(settings_document(), std::move(env), dsl::settings_actions());
        return dsl::Session(editor_study::read_source(argv[3]), argv[3], std::move(env), dsl::settings_actions());
    };
    auto dashboard = [&] {
        auto env = dsl::dashboard_environment();
        editor_study::apply_colors(env, argv[2]);
        if (typed) return dsl::Session(dashboard_document(), std::move(env), list_actions());
        return dsl::Session(editor_study::read_source(argv[4]), argv[4], std::move(env), list_actions());
    };
    auto env = editor_environment(dsl::settings_environment());
    editor_study::apply_colors(env, argv[2]);
    auto editor = typed ? dsl::Session(editor_document(), std::move(env), dock_actions())
                        : dsl::Session(editor_study::read_source(argv[5]), argv[5], std::move(env), dock_actions());

    const auto baseline = run_sessions(settings(), dashboard());
    const auto input_frames = settings_input(settings());
    const auto list_frames = dashboard_edits(dashboard());
    const auto editor_frames = editor_docking(std::move(editor));
    const auto write_frame = [](const auto& frame) { pc::detail::frame(std::cout, frame); };
    std::cout << "{\"authoring\":";
    pc::write_trace(std::cout, baseline);
    std::cout << ",\"text_input\":";
    pc::detail::array(std::cout, input_frames, write_frame);
    std::cout << ",\"card_edits\":";
    pc::detail::array(std::cout, list_frames, write_frame);
    std::cout << ",\"docking\":";
    pc::detail::array(std::cout, editor_frames, write_frame);
    std::cout << "}\n";
    return std::cout ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
