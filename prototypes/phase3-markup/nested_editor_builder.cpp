#include "app.hpp"
#include "nested_editor_preview.hpp"
#include "nested_editor_properties.hpp"

namespace {
namespace builder = graphics_ui::cpp_builder;
namespace pc = builder::pc;
using namespace nested_editor;
using Selection = builder::State<std::string>;

builder::Element inspector_row(const Properties& properties, const std::string& key, int x, const std::string& selected) {
    return builder::element(key + ".selection", "label").at(x, 96, properties.row.width, properties.row.height)
        .label(properties.prefix + selected).bind(selected);
}

void inspector_card(builder::Element& root, const Properties& properties, const std::string& key,
                    int x, const std::string& heading, const std::string& selected) {
    root.add(builder::element(key + ".heading", "label").at(x, 54, 224, 28).label(heading));
    root.add(inspector_row(properties, key, x, selected));
}

builder::Element selection_button(const char* id, int y, std::string caption, Selection selection) {
    return builder::element(id, "button").at(16, y, 176, 30).label(caption)
        .event([selection, caption = std::move(caption)](const pc::Value&) mutable { selection.set(caption); });
}

class Preview {
public:
    Preview(Properties properties, std::string selected)
        : selection_(std::move(selected)), view_([selection = selection_, properties = std::move(properties)] {
            auto root = builder::element("editor.root", "canvas");
            root.add(selection_button(camera_button, 54, "Camera", selection));
            root.add(selection_button(scene_button, 96, "Scene", selection));
            root.add(builder::element("editor.viewport", "label").at(244, 180, 600, 300).label("Viewport"));
            inspector_card(root, properties, "editor.scene", 244, "Scene Inspector", selection.get());
            inspector_card(root, properties, "editor.preview", 568, "Preview Inspector", selection.get());
            return builder::Tree{std::move(root), builder::theme(true)};
        }) {
        view_.watch(selection_);
    }

    const std::string& selected() const { return selection_.get(); }
    builder::View::Handle handle(const char* id) const { return view_.handle(id); }
    void prepare(int sequence, const std::string& event) {
        view_.prepare(960, 540);
        sequence_ = sequence;
        event_ = event;
    }
    pc::Frame frame(int sequence, const std::string& event) {
        prepare(sequence, event);
        return record_prepared();
    }
    pc::Frame record_prepared() const { return view_.record_prepared("editor", sequence_, event_); }

private:
    Selection selection_;
    builder::View view_;
    int sequence_{};
    std::string event_;
};
}

int main(int argc, char** argv) try {
    const auto revisions = typed_revisions(authored_properties());
    if (argc == 2 && std::string_view(argv[1]) == "--runtime") {
        run_selection_samples(Preview(revisions[combined], "Scene"));
        return std::cout ? 0 : 1;
    }
    ensure(argc == 1, "Usage: gui_phase3_nested_builder [--runtime]");
    run_preview<std::invalid_argument>(Preview(revisions[base], "Scene"),
        [&](Revision revision, const Preview& live) { return Preview(revisions[revision], live.selected()); },
        [](const std::invalid_argument& error) {
            ensure(std::string_view(error.what()) == "Invalid builder bounds", "Unexpected Builder rejection");
            return Diagnostic{"E_LAYOUT", 0, {}, error.what()};
        });
    return std::cout ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
