#pragma once

#include <graphics-ui/core/render.hpp>

#include <iomanip>
#include <ostream>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>

namespace graphics_ui::example {
using namespace graphics_ui::core;

inline void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

template<class T>
T checked(Result<T> result, std::string_view operation) {
    if (!result) {
        throw std::runtime_error(std::string(operation) + " failed with Core error " +
                                 std::to_string(static_cast<int>(result.error())));
    }
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

inline LayoutNode box(ComponentHandle handle, LayoutKind kind, double width, std::optional<double> height = {}) {
    LayoutStyle style;
    style.kind = kind;
    style.preferred_width = width;
    style.preferred_height = height;
    return {handle, style, {}};
}

inline std::ostream& rect(std::ostream& out, const LayoutRect& value) {
    return out << '(' << value.x << ',' << value.y << ',' << value.width << ',' << value.height << ')';
}

inline std::ostream& color(std::ostream& out, const RenderColor& value) {
    return out << unsigned{value.red} << ',' << unsigned{value.green} << ',' << unsigned{value.blue} << ',' << unsigned{value.alpha};
}

inline void snapshot(std::ostream& out, std::string_view name, const LayoutFrame& frame, const RenderRecording& recording) {
    require(frame.treeRevision() == recording.treeRevision(), "Layout and recording have different tree revisions");
    out << "frame " << name << " revision=" << frame.treeRevision() << " boxes=" << frame.boxes().size()
        << " draws=" << recording.draws().size() << '\n';
    for (const auto& value : recording.draws()) {
        std::visit([&](const auto& draw) {
            using Draw = std::decay_t<decltype(draw)>;
            if constexpr (std::is_same_v<Draw, LinearGradient>) {
                out << "gradient " << (draw.axis == GradientAxis::horizontal ? "horizontal" : "vertical");
            } else if constexpr (std::is_same_v<Draw, DropShadow>) {
                out << "shadow radius=" << draw.radius;
            } else if constexpr (std::is_same_v<Draw, DrawText>) {
                out << "text " << std::quoted(draw.utf8) << " font=" << draw.font << " em=" << draw.em_size;
            } else if constexpr (std::is_same_v<Draw, DrawImage>) {
                out << "image owner=" << draw.image.owner << " generation=" << draw.image.generation << " id=" << draw.image.value;
                rect(out << " uv=", draw.uv);
            } else {
                out << "rect";
            }
            rect(out << " bounds=", draw.bounds);
            if constexpr (std::is_same_v<Draw, LinearGradient>) {
                color(out << " start=", draw.start);
                color(out << " end=", draw.end);
            } else if constexpr (std::is_same_v<Draw, DrawImage>) {
                color(out << " tint=", draw.tint);
            } else {
                color(out << " rgba=", draw.color);
            }
        }, value.command);
        out << " clip=";
        if (value.clip) rect(out, *value.clip);
        else out << "none";
        rect(out << " visible=", value.visible_bounds) << '\n';
    }
}
} // namespace graphics_ui::example
