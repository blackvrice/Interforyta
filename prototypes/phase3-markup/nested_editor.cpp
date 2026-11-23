#include "host.hpp"
#include "editor_model.hpp"
#include "nested_editor_properties.hpp"

#include <array>
#include <source_location>

namespace {
constexpr auto typed_file = "nested_editor.cpp";
constexpr auto camera_button = "editor.select-camera";
constexpr auto scene_button = "editor.select-scene";

dsl::Location location(std::source_location source = std::source_location::current()) {
    return {static_cast<int>(source.line()), static_cast<int>(source.column())};
}

void add_node(dsl::aot::Output& output, const dsl::Environment& env, pc::Node node) {
    output.reserve(node.id, location());
    output.finish(env, std::move(node));
}

void inspector_row(dsl::aot::Output& output, const dsl::Environment& env, const nested_editor::Properties& properties,
                   const std::string& key, int row_x, dsl::Location call) try {
    const auto bounds_at = location();
    const auto [width, height] = properties.row;
    const auto bounds = dsl::aot::bounds(typed_file, bounds_at, "fixed",
        {{std::int64_t{row_x}, bounds_at}, {std::int64_t{96}, bounds_at},
         {std::int64_t{width}, bounds_at}, {std::int64_t{height}, bounds_at}}, 0, 0);
    const auto& selected = std::get<std::string>(env.values.at("selected"));
    add_node(output, env, {key + ".selection", "label", bounds, properties.prefix + selected, selected});
} catch (const dsl::Diagnostic& error) {
    throw dsl::component_error(typed_file, error, "InspectorRow", call);
}

void inspector_card(dsl::aot::Output& output, const dsl::Environment& env, const nested_editor::Properties& properties,
                    const std::string& key, int row_x, std::string heading, dsl::Location call) try {
    add_node(output, env, {key + ".heading", "label", {row_x, 54, 224, 28}, std::move(heading), {}});
    inspector_row(output, env, properties, key, row_x, location());
} catch (const dsl::Diagnostic& error) {
    throw dsl::component_error(typed_file, error, "InspectorCard", call);
}

dsl::Actions selection_actions() {
    auto actions = editor_study::actions();
    actions.emplace("select_scene", dsl::Action{dsl::Type::null_value, [](dsl::Environment& env, const pc::Value&) {
        env.values.at("selected") = std::string("Scene");
    }});
    return actions;
}

dsl::Session typed_session(nested_editor::Properties properties, dsl::Environment env) {
    return dsl::Session(typed_file, "editor", std::move(env), selection_actions(),
        [properties = std::move(properties)](const dsl::Environment& snapshot, int sequence, std::string event) {
            dsl::aot::Output output(typed_file, "editor", snapshot, sequence, std::move(event));
            const auto& frame = output.result.frame;
            add_node(output, snapshot, {"editor.root", "canvas", {0, 0, frame.width, frame.height}, "", {}});
            add_node(output, snapshot, {camera_button, "button", {16, 54, 176, 30}, "Camera", {}});
            add_node(output, snapshot, {scene_button, "button", {16, 96, 176, 30}, "Scene", {}});
            output.result.events.emplace(camera_button, "select_camera");
            output.result.events.emplace(scene_button, "select_scene");
            add_node(output, snapshot, {"editor.viewport", "label", {244, 180, 600, 300}, "Viewport", {}});
            inspector_card(output, snapshot, properties, "editor.scene", 244, "Scene Inspector", location());
            inspector_card(output, snapshot, properties, "editor.preview", 568, "Preview Inspector", location());
            return std::move(output.result);
        });
}

dsl::Environment initial_environment() {
    return editor_study::initial_environment(dsl::settings_environment());
}

void write_diagnostic(const dsl::Diagnostic& error) {
    std::cout << "{\"code\":";
    pc::detail::string(std::cout, error.code);
    std::cout << ",\"line\":" << error.location.line << ",\"calls\":";
    pc::detail::array(std::cout, error.component_calls, [](const auto& call) {
        std::cout << "{\"name\":";
        pc::detail::string(std::cout, call.name);
        std::cout << ",\"line\":" << call.at.line << '}';
    });
    std::cout << '}';
}

template<class MakeSession>
void run_preview(MakeSession make) {
    auto live = make(0, initial_environment());
    std::vector<pc::Frame> frames{live.frame(0, "initial")};
    require(live.handle(camera_button).send(), "Camera command was not accepted");
    frames.push_back(live.frame(1, "select_camera"));

    int retired_handles = 0;
    const auto publish = [&](std::size_t revision, const char* event) {
        auto candidate = make(revision, live.environment());
        auto frame = candidate.frame(static_cast<int>(frames.size()), event);
        const auto& previous = frames.back().nodes;
        require(std::equal(previous.begin(), previous.end(), frame.nodes.begin(), frame.nodes.end(),
                           [](const auto& left, const auto& right) { return left.id == right.id && left.role == right.role; }),
                "Edit changed Stable IDs or roles");
        const auto retired = live.handle(scene_button);
        frames.push_back(std::move(frame));
        live = std::move(candidate);
        require(!retired.send(), "Retired preview accepted input");
        ++retired_handles;
    };
    publish(1, "definition");
    publish(2, "style");
    publish(3, "combined");

    const auto retained_handle = live.handle(scene_button);
    std::optional<dsl::Diagnostic> error;
    try {
        publish(4, "invalid");
    } catch (const dsl::Diagnostic& diagnostic) {
        error = diagnostic;
    }
    require(error.has_value(), "Invalid shared style was accepted");
    const auto retained_frame = live.record_prepared();
    require(retained_handle.send(), "Retained preview stopped accepting input");
    frames.push_back(live.frame(5, "select_scene"));
    publish(5, "recovered");

    std::cout << "{\"frames\":";
    pc::detail::array(std::cout, frames, [](const auto& frame) { pc::detail::frame(std::cout, frame); });
    std::cout << ",\"rejection\":";
    write_diagnostic(*error);
    std::cout << ",\"retained\":";
    pc::detail::frame(std::cout, retained_frame);
    std::cout << ",\"retired_handles_rejected\":" << retired_handles << "}\n";
}
}

int main(int argc, char** argv) try {
    const auto base = nested_editor::authored_properties();
    if (argc == 2 && std::string_view(argv[1]) == "--authored") {
        auto session = typed_session(base, initial_environment());
        session.prepare(0, "initial");
        require(session.handle(camera_button).send(), "Camera command was not accepted");
        pc::detail::frame(std::cout, session.frame(1, "select_camera"));
        std::cout << '\n';
    } else if (argc == 2 && std::string_view(argv[1]) == "--typed") {
        const std::string prefix = "Inspect: ";
        constexpr nested_editor::RowStyle expanded{272, 40};
        const std::array<nested_editor::Properties, 6> revisions{{
            base, {prefix, base.row}, {base.prefix, expanded}, {prefix, expanded}, {prefix, {0, 40}}, {prefix, base.row},
        }};
        run_preview([&](std::size_t revision, dsl::Environment env) {
            return typed_session(revisions.at(revision), std::move(env));
        });
    } else if (argc == 7) {
        run_preview([&](std::size_t revision, dsl::Environment env) {
            const auto* path = argv[revision + 1];
            return dsl::Session(editor_study::read_source(path), path, std::move(env), selection_actions());
        });
    } else {
        throw std::invalid_argument("Usage: gui_phase3_nested_editor --authored | --typed | base.gui definition.gui style.gui combined.gui invalid.gui recovered.gui");
    }
    return std::cout ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
