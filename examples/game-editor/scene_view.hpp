#pragma once

#include "scene.hpp"

#include <graphics-ui/core/render.hpp>

namespace graphics_ui::example::game_editor {
using namespace core;

struct Vec3 { double x{}, y{}, z{}; };
struct SceneCamera {
    double yaw = 0., pitch = .17, distance = 22.;
    bool operator==(const SceneCamera&) const = default;
    void orbit(double horizontal, double vertical);
    void dolly(double factor);
};
struct SceneBox {
    EntityId id;
    Vec3 center;
    double radius;
    RenderColor color;
};

[[nodiscard]] std::vector<SceneBox> sceneBoxes(const Scene& scene);
[[nodiscard]] std::array<float, 4> project3D(SceneCamera camera, double aspect, Vec3 point);
[[nodiscard]] std::optional<LayoutPoint> projectPixel(SceneCamera camera, LayoutRect area, Vec3 point);
[[nodiscard]] std::optional<EntityId> pick3D(std::span<const SceneBox> boxes, SceneCamera camera, LayoutRect area, LayoutPoint point);

} // namespace graphics_ui::example::game_editor
