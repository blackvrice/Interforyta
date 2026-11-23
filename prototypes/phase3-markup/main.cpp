#include "host.hpp"
#include "aot_runtime.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace {
std::string read_source(const char* path) {
    if (!std::filesystem::is_regular_file(path) || std::filesystem::file_size(path) > 65536)
        throw std::runtime_error("Invalid markup study source file");
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("Cannot open markup study source file");
    std::ostringstream contents;
    contents << stream.rdbuf();
    return contents.str();
}

void apply_colors(dsl::Environment& environment, const char* path) {
    std::istringstream colors(read_source(path));
    std::string theme, color;
    while (colors >> theme) {
        if (!(colors >> color) || (theme != "dark" && theme != "light") || color.size() != 7 || color[0] != '#' ||
            color.find_first_not_of("0123456789abcdef", 1) != std::string::npos)
            throw std::runtime_error("Invalid markup study text color");
        environment.values.at(theme + ".text") = color;
    }
}

dsl::Interpreter::Result typed_editor(const dsl::Environment& environment, int sequence, std::string event) {
    dsl::aot::Output output("typed-editor", "editor", environment, sequence, std::move(event));
    const auto add = [&](pc::Node node) {
        output.reserve(node.id, {});
        output.finish(environment, std::move(node));
    };
    const auto& selected = std::get<std::string>(environment.values.at("selected"));
    const auto& viewport = output.result.frame;
    add({"editor.root", "canvas", {0, 0, viewport.width, viewport.height}, "", {}});
    add({"editor.explorer", "label", {16, 16, 180, 32}, "Explorer", {}});
    add({"editor.select-camera", "button", {16, 64, 180, 32}, "Camera", {}});
    output.result.events.emplace("editor.select-camera", "select_camera");
    add({"editor.viewport", "label", {212, 16, 504, 508}, "Viewport", {}});
    add({"editor.inspector", "label", {732, 16, 212, 32}, "Inspector: " + selected, selected});
    return std::move(output.result);
}

std::vector<pc::Frame> run_editor(const char* path, dsl::Environment environment, bool use_typed_editor) {
    environment.values["width"] = std::int64_t{960};
    environment.values["height"] = std::int64_t{540};
    environment.values["selected"] = std::string("Scene");
    dsl::Actions actions;
    actions.emplace("select_camera", dsl::Action{dsl::Type::null_value, [](dsl::Environment& env, const pc::Value&) {
        env.values.at("selected") = std::string("Camera");
    }});
    auto editor = use_typed_editor
        ? dsl::Session("typed-editor", "editor", std::move(environment), std::move(actions), typed_editor)
        : dsl::Session(read_source(path), path, std::move(environment), std::move(actions));
    std::vector<pc::Frame> frames;
    frames.push_back(editor.frame(0, "initial"));
    require(editor.handle("editor.select-camera").send(), "Editor selection action was not accepted");
    frames.push_back(editor.frame(1, "select_camera"));
    return frames;
}
}

int main(int argc, char** argv) try {
    const bool use_typed_editor = argc == 6 && std::string_view(argv[5]) == "--typed-editor";
    if (argc != 5 && !use_typed_editor)
        throw std::invalid_argument("Usage: gui_phase3_markup settings.gui dashboard.gui editor.gui text-colors.txt [--typed-editor]");
    auto settings = dsl::settings_environment();
    auto dashboard = dsl::dashboard_environment();
    auto editor = dsl::settings_environment();
    apply_colors(settings, argv[4]);
    apply_colors(dashboard, argv[4]);
    apply_colors(editor, argv[4]);
    auto trace = run_sessions(dsl::Session(read_source(argv[1]), argv[1], std::move(settings), dsl::settings_actions()),
                              dsl::Session(read_source(argv[2]), argv[2], std::move(dashboard), dsl::dashboard_actions()));
    auto editor_frames = run_editor(argv[3], std::move(editor), use_typed_editor);
    std::cout << "{\"authoring\":";
    pc::write_trace(std::cout, trace);
    std::cout << ",\"editor\":";
    pc::detail::array(std::cout, editor_frames, [](const auto& frame) { pc::detail::frame(std::cout, frame); });
    if (use_typed_editor) std::cout << ",\"editor_mode\":\"typed-cpp\"";
    std::cout << "}\n";
    return std::cout ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
