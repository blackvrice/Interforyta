#include "engine.hpp"
#include "nested_editor_preview.hpp"
#include "nested_editor_properties.hpp"

namespace {
namespace hybrid = graphics_ui::hybrid;
namespace pc = hybrid::pc;
using namespace nested_editor;

struct Model {
    std::string selected;
    void validate() const {
        if (selected != "Scene" && selected != "Camera") throw std::invalid_argument("Invalid Editor selection");
    }
};
using Description = hybrid::Description<Model>;

void inspector_row(Description& result, const hybrid::Sheet& style, const std::string& key,
                   int x, const std::string& prefix, const Model& model) {
    result.widgets.push_back({{key + ".selection", "label",
        {x, 96, style.metric("nested_counter_width"), style.metric("nested_counter_height")},
        prefix + model.selected, model.selected}, {}});
}

void inspector_card(Description& result, const hybrid::Sheet& style, const std::string& key,
                    int x, const std::string& heading, const std::string& prefix, const Model& model) {
    result.widgets.push_back({{key + ".heading", "label", {x, 54, 224, 28}, heading, {}}, {}});
    inspector_row(result, style, key, x, prefix, model);
}

hybrid::Widget<Model> selection_button(const char* id, int y, const std::string& caption) {
    return {{id, "button", {16, y, 176, 30}, caption, {}}, [caption](Model& model, const pc::Value&) {
        model.selected = caption;
    }};
}

hybrid::View<Model> make_view(std::string selected, std::string prefix, const char* style_path) {
    auto style = std::make_shared<hybrid::Styles>(style_path, [](const hybrid::Sheet& sheet) {
        (void)sheet.metric("nested_counter_width");
        (void)sheet.metric("nested_counter_height");
    });
    return hybrid::View<Model>({std::move(selected)}, std::move(style),
        [prefix = std::move(prefix)](const Model& model, const hybrid::Sheet& sheet) {
            Description result{"editor", 960, 540, true, {}};
            result.widgets.push_back({{"editor.root", "canvas", {0, 0, 960, 540}, "", {}}, {}});
            result.widgets.push_back(selection_button(camera_button, 54, "Camera"));
            result.widgets.push_back(selection_button(scene_button, 96, "Scene"));
            result.widgets.push_back({{"editor.viewport", "label", {244, 180, 600, 300}, "Viewport", {}}, {}});
            inspector_card(result, sheet, "editor.scene", 244, "Scene Inspector", prefix, model);
            inspector_card(result, sheet, "editor.preview", 568, "Preview Inspector", prefix, model);
            return result;
        });
}
}

int main(int argc, char** argv) try {
    const auto revisions = typed_revisions(authored_properties());
    if (argc == 3 && std::string_view(argv[1]) == "--runtime") {
        run_selection_samples(make_view("Scene", revisions[combined].prefix, argv[2]));
        return std::cout ? 0 : 1;
    }
    ensure(argc == 7, "Usage: gui_phase3_nested_hybrid --runtime combined.gstyle | base.gstyle definition.gstyle style.gstyle combined.gstyle invalid.gstyle recovered.gstyle");
    run_preview<hybrid::StyleError>(make_view("Scene", revisions[base].prefix, argv[1]),
        [&](Revision revision, const auto& live) {
            return make_view(live.model().selected, revisions[revision].prefix, argv[revision + 1]);
        },
        [](const hybrid::StyleError& error) {
            ensure(error.code == "E_STYLE_RANGE" && error.message == "invalid layout.nested_counter_width",
                   "Unexpected Hybrid rejection");
            return Diagnostic{error.code, error.at.line, {}, error.message};
        });
    return std::cout ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
