#include "host.hpp"
#include "editor_model.hpp"
#include "nested_editor_preview.hpp"
#include "nested_editor_properties.hpp"

#include <array>
#include <source_location>

namespace {
constexpr auto typed_file = "nested_editor.cpp";
using nested_editor::camera_button;
using nested_editor::scene_button;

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

nested_editor::Diagnostic describe(const dsl::Diagnostic& error) {
    nested_editor::Diagnostic result{error.code, error.location.line, {}, error.message};
    for (const auto& call : error.component_calls) result.calls.push_back({call.name, call.at.line});
    return result;
}
}

int main(int argc, char** argv) try {
    const auto base = nested_editor::authored_properties();
    if ((argc == 2 || argc == 3) && std::string_view(argv[1]) == "--runtime") {
        auto session = argc == 2
            ? typed_session(nested_editor::typed_revisions(base).at(nested_editor::combined), initial_environment())
            : dsl::Session(editor_study::read_source(argv[2]), argv[2], initial_environment(), selection_actions());
        nested_editor::run_selection_samples(std::move(session));
        return std::cout ? 0 : 1;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--authored") {
        auto session = typed_session(base, initial_environment());
        session.prepare(0, "initial");
        require(session.handle(camera_button).send(), "Camera command was not accepted");
        pc::detail::frame(std::cout, session.frame(1, "select_camera"));
        std::cout << '\n';
    } else {
        const bool typed = argc == 2 && std::string_view(argv[1]) == "--typed";
        const bool mixed = argc == 8 && std::string_view(argv[1]) == "--mixed";
        require(typed || mixed || argc == 7,
                "Usage: gui_phase3_nested_editor --authored | --typed | --runtime [combined.gui] | "
                "[--mixed] base.gui definition.gui style.gui combined.gui invalid.gui recovered.gui");
        const auto revisions = nested_editor::typed_revisions(base);
        const auto make = [&](nested_editor::Revision revision, dsl::Environment env) {
            if (typed || (mixed && (revision == nested_editor::definition || revision == nested_editor::combined ||
                                    revision == nested_editor::repaired)))
                return typed_session(revisions.at(revision), std::move(env));
            const auto* path = argv[revision + (mixed ? 2 : 1)];
            return dsl::Session(editor_study::read_source(path), path, std::move(env), selection_actions());
        };
        nested_editor::run_preview<dsl::Diagnostic>(make(nested_editor::base, initial_environment()),
            [&](auto revision, const auto& live) { return make(revision, live.environment()); }, describe);
    }
    return std::cout ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
