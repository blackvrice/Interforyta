#pragma once

#include "aot_runtime.hpp"
#include "editor_document.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace editor_study {
namespace dsl = graphics_ui::declarative_dsl;
namespace pc = dsl::pc;

inline std::string read_source(const char* path) {
    if (!std::filesystem::is_regular_file(path) || std::filesystem::file_size(path) > 65536)
        throw std::runtime_error("Invalid markup study source file");
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("Cannot open markup study source file");
    std::ostringstream contents;
    contents << stream.rdbuf();
    return contents.str();
}

inline void apply_colors(dsl::Environment& environment, const char* path) {
    std::istringstream colors(read_source(path));
    std::string theme, color;
    while (colors >> theme) {
        if (!(colors >> color) || (theme != "dark" && theme != "light") || color.size() != 7 || color[0] != '#' ||
            color.find_first_not_of("0123456789abcdef", 1) != std::string::npos)
            throw std::runtime_error("Invalid markup study text color");
        environment.values.at(theme + ".text") = color;
    }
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
