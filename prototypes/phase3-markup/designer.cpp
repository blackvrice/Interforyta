#include "host.hpp"
#include "editor_model.hpp"

#include <chrono>

namespace {
void record_preview(const char* markup_path) {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    auto environment = editor_study::initial_environment(dsl::settings_environment());
    auto session = markup_path
        ? dsl::Session(editor_study::read_source(markup_path), markup_path, std::move(environment), editor_study::actions())
        : editor_study::from_typed(editor_study::authored_editor(), std::move(environment));
    session.prepare(0, "initial");
    require(session.handle("editor.select-camera").send(), "Editor selection action was not accepted");
    session.prepare(1, "select_camera");
    const auto ready_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
    std::cout << "{\"ready_ns\":" << ready_ns << ",\"frame\":";
    pc::detail::frame(std::cout, session.record_prepared());
    std::cout << "}\n";
}

void export_authored_editor() {
    for (const auto& node : editor_study::authored_editor()) {
        std::cout << node.id << '\t' << node.role << '\t';
        if (node.bounds) {
            const auto& bounds = *node.bounds;
            std::cout << bounds.x << ' ' << bounds.y << ' ' << bounds.width << ' ' << bounds.height;
        } else {
            std::cout << "fill";
        }
        std::cout << '\t' << node.binding << '\t' << node.action << '\t' << node.text << '\n';
    }
}

editor_study::Document read_typed_editor(const char* path) {
    auto document = editor_study::authored_editor();
    std::istringstream input(editor_study::read_source(path));
    for (auto& node : document) {
        std::string row;
        require(static_cast<bool>(std::getline(input, row)), "Missing typed Editor node");
        std::istringstream fields(row);
        std::string id, role, layout, binding, action;
        require(std::getline(fields, id, '\t') && std::getline(fields, role, '\t') &&
                std::getline(fields, layout, '\t') && std::getline(fields, binding, '\t') &&
                std::getline(fields, action, '\t') && !fields.eof(), "Invalid typed Editor fields");
        require(id == node.id && role == node.role && binding == node.binding && action == node.action,
                "Typed Editor identity or behavior changed");
        node.text.clear();
        std::getline(fields, node.text);
        require(node.text.find_first_of("\t\r") == std::string::npos, "Invalid typed Editor text");
        if (node.bounds) {
            std::istringstream numbers(layout);
            auto& bounds = *node.bounds;
            require(static_cast<bool>(numbers >> bounds.x >> bounds.y >> bounds.width >> bounds.height),
                    "Invalid typed Editor bounds");
            require((numbers >> std::ws).eof() && bounds.x >= 0 && bounds.y >= 0 && bounds.width > 0 && bounds.height > 0 &&
                    bounds.x <= 1048576 && bounds.y <= 1048576 && bounds.width <= 1048576 && bounds.height <= 1048576,
                    "Typed Editor bounds outside supported range");
        } else {
            require(layout == "fill" && node.text.empty(), "Typed Editor root changed");
        }
    }
    std::string extra;
    require(!std::getline(input, extra), "Unexpected typed Editor node");
    return document;
}

struct Rejection {
    std::string code;
    int line{};
    pc::Frame retained;
};

struct Preview {
    dsl::Session live = editor_study::from_typed(editor_study::authored_editor(),
        editor_study::initial_environment(dsl::settings_environment()));
    std::vector<pc::Frame> frames;
    std::vector<Rejection> rejected;
    int retiring_handles_rejected{};

    dsl::Session markup(const char* path) const {
        return dsl::Session(editor_study::read_source(path), path, live.environment(), editor_study::actions());
    }

    void publish(dsl::Session staged, const char* event) {
        auto frame = staged.frame(static_cast<int>(frames.size()), event);
        const auto& previous = frames.back().nodes;
        require(std::equal(previous.begin(), previous.end(), frame.nodes.begin(), frame.nodes.end(),
                           [](const auto& left, const auto& right) { return left.id == right.id && left.role == right.role; }),
                "Preview candidate changed Stable IDs or roles");
        auto retiring = live.handle("editor.select-camera");
        frames.push_back(std::move(frame));
        live = std::move(staged);
        require(!retiring.send(), "Handle from replaced preview was accepted");
        ++retiring_handles_rejected;
    }

    void reject(const char* path) {
        try {
            auto staged = markup(path);
            staged.prepare(static_cast<int>(frames.size()), "rejected");
        } catch (const dsl::Diagnostic& error) {
            rejected.push_back({error.code, error.location.line, live.record_prepared()});
            return;
        }
        throw std::runtime_error("Invalid preview candidate was accepted");
    }
};
}

int main(int argc, char** argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--export") {
        export_authored_editor();
        return std::cout ? 0 : 1;
    }
    if ((argc == 2 || argc == 3) && std::string_view(argv[1]) == "--preview") {
        record_preview(argc == 3 ? argv[2] : nullptr);
        return std::cout ? 0 : 1;
    }
    if (argc != 7)
        throw std::invalid_argument("Usage: gui_phase3_designer --export | --preview [editor.gui] | "
                                    "edited.gui invalid-name.gui invalid-layout.gui undo.tsv redo.gui edited.tsv");

    Preview preview;
    auto& live = preview.live;
    preview.frames.push_back(live.frame(0, "initial"));
    require(live.handle("editor.select-camera").send(), "Editor selection action was not accepted");
    preview.frames.push_back(live.frame(1, "select_camera"));
    preview.publish(preview.markup(argv[1]), "xml_edit");
    auto retained = live.handle("editor.select-camera");
    preview.reject(argv[2]);
    preview.reject(argv[3]);
    require(retained.send(), "Live input handle was invalidated by a rejected preview");
    preview.frames.push_back(live.frame(3, "retained_input"));
    preview.publish(editor_study::from_typed(read_typed_editor(argv[4]), live.environment()), "typed_undo");
    preview.publish(preview.markup(argv[5]), "xml_redo");
    preview.publish(editor_study::from_typed(read_typed_editor(argv[6]), live.environment()), "typed_roundtrip");

    std::cout << "{\"frames\":";
    pc::detail::array(std::cout, preview.frames, [](const auto& frame) { pc::detail::frame(std::cout, frame); });
    std::cout << ",\"rejections\":";
    pc::detail::array(std::cout, preview.rejected, [](const Rejection& rejection) {
        std::cout << "{\"code\":";
        pc::detail::string(std::cout, rejection.code);
        std::cout << ",\"line\":" << rejection.line << ",\"retained\":";
        pc::detail::frame(std::cout, rejection.retained);
        std::cout << '}';
    });
    std::cout << ",\"retired_handles_rejected\":" << preview.retiring_handles_rejected << "}\n";
    return std::cout ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
