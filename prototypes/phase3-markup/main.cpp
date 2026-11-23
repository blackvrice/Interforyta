#include "host.hpp"
#include "editor_model.hpp"

namespace {
using editor_study::read_source;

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

std::vector<pc::Frame> run_editor(const char* path, dsl::Environment environment, bool use_typed_editor) {
    environment = editor_study::initial_environment(std::move(environment));
    auto editor = use_typed_editor
        ? editor_study::from_typed(editor_study::authored_editor(), std::move(environment))
        : dsl::Session(read_source(path), path, std::move(environment), editor_study::actions());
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
