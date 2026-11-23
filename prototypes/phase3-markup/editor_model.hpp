#pragma once

#include "aot_runtime.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace editor_study {
namespace dsl = graphics_ui::declarative_dsl;
namespace pc = dsl::pc;

struct Node {
    std::string id, role;
    std::optional<pc::Rect> bounds;
    std::string binding, action, text;
};

using Document = std::vector<Node>;

inline Document authored_editor() {
    return {
        {"editor.root", "canvas", {}, "", "", ""},
        {"editor.explorer", "label", pc::Rect{16, 16, 180, 32}, "", "", "Explorer"},
        {"editor.select-camera", "button", pc::Rect{16, 64, 180, 32}, "", "select_camera", "Camera"},
        {"editor.viewport", "label", pc::Rect{212, 16, 504, 508}, "", "", "Viewport"},
        {"editor.inspector", "label", pc::Rect{732, 16, 212, 32}, "selected", "", "Inspector: "},
    };
}

inline std::string read_source(const char* path) {
    if (!std::filesystem::is_regular_file(path) || std::filesystem::file_size(path) > 65536)
        throw std::runtime_error("Invalid markup study source file");
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("Cannot open markup study source file");
    std::ostringstream contents;
    contents << stream.rdbuf();
    return contents.str();
}

inline dsl::Environment initial_environment(dsl::Environment environment) {
    environment.values["width"] = std::int64_t{960};
    environment.values["height"] = std::int64_t{540};
    environment.values["selected"] = std::string("Scene");
    return environment;
}

inline dsl::Actions actions() {
    return {{"select_camera", dsl::Action{dsl::Type::null_value, [](dsl::Environment& env, const pc::Value&) {
        env.values.at("selected") = std::string("Camera");
    }}}};
}

inline dsl::Session from_typed(Document document, dsl::Environment environment) {
    return dsl::Session("typed-editor", "editor", std::move(environment), actions(),
        [document = std::move(document)](const dsl::Environment& env, int sequence, std::string event) {
            dsl::aot::Output output("typed-editor", "editor", env, sequence, std::move(event));
            const auto& frame = output.result.frame;
            for (const auto& item : document) {
                output.reserve(item.id, {});
                pc::Node node{item.id, item.role, item.bounds.value_or(pc::Rect{0, 0, frame.width, frame.height}),
                              item.text, {}};
                if (!item.binding.empty()) {
                    node.value = env.values.at(item.binding);
                    node.text += std::get<std::string>(node.value);
                }
                if (!item.action.empty()) output.result.events.emplace(item.id, item.action);
                output.finish(env, std::move(node));
            }
            return std::move(output.result);
        });
}
}
