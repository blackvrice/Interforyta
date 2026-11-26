#include "scene_view.hpp"
#include "../docking/workspace.hpp"

#include <cmath>
#include <numbers>

namespace graphics_ui::example::game_editor {
namespace {
constexpr double tangent = .57735026919, near_plane = .2, far_plane = 250.;
Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator*(Vec3 a, double value) { return {a.x * value, a.y * value, a.z * value}; }
double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
struct Basis { Vec3 eye, forward, right, up; };
Basis basis(SceneCamera camera) {
    const double cy = std::cos(camera.yaw), sy = std::sin(camera.yaw), cp = std::cos(camera.pitch), sp = std::sin(camera.pitch);
    const Vec3 forward{-sy * cp, -sp, cy * cp};
    return {forward * -camera.distance, forward, {cy, 0, sy}, {-sy * sp, cp, cy * sp}};
}

std::optional<double> intersectBox(const SceneBox& box, Vec3 from, Vec3 direction) {
    const std::array starts{from.x, from.y, from.z};
    const std::array directions{direction.x, direction.y, direction.z};
    const std::array centers{box.center.x, box.center.y, box.center.z};
    double near = near_plane, far = far_plane;
    for (std::size_t axis = 0; axis < starts.size(); ++axis) {
        const auto low = centers[axis] - box.radius, high = centers[axis] + box.radius;
        if (std::abs(directions[axis]) < 1e-12) {
            if (starts[axis] < low || starts[axis] > high) return {};
            continue;
        }
        const auto first = (low - starts[axis]) / directions[axis], last = (high - starts[axis]) / directions[axis];
        near = std::max(near, std::min(first, last));
        far = std::min(far, std::max(first, last));
        if (near > far) return {};
    }
    return near;
}
} // namespace

void SceneCamera::orbit(double horizontal, double vertical) {
    yaw = std::remainder(yaw + horizontal, 2 * std::numbers::pi);
    pitch = std::clamp(pitch + vertical, -1.35, 1.35);
}

void SceneCamera::dolly(double factor) {
    if (std::isfinite(factor) && factor > 0) distance = std::clamp(distance * factor, 5., 100.);
}

std::vector<SceneBox> sceneBoxes(const Scene& scene) {
    std::vector<SceneBox> boxes;
    for (const auto& [id, entity] : scene.entities()) {
        if (entity.kind == Kind::group) continue;
        const auto world = scene.world(id).value();
        if (!world.visible) continue;
        const auto* asset = entity.asset ? scene.asset(*entity.asset) : nullptr;
        const auto color = asset ? asset->tint : std::array<std::uint8_t, 3>{145, 162, 183};
        const auto& position = world.position;
        boxes.push_back({id, {static_cast<double>(position[0]), static_cast<double>(position[1]), static_cast<double>(position[2])},
                         entity.kind == Kind::mesh ? .9 : .52, {color[0], color[1], color[2], 255}});
    }
    return boxes;
}

std::array<float, 4> project3D(SceneCamera camera, double aspect, Vec3 point) {
    const auto view = basis(camera);
    const auto delta = point - view.eye;
    const auto z = dot(delta, view.forward);
    return {static_cast<float>(dot(delta, view.right) / (tangent * aspect)), static_cast<float>(dot(delta, view.up) / tangent),
            static_cast<float>((z - near_plane) * far_plane / (far_plane - near_plane)), static_cast<float>(z)};
}

std::optional<LayoutPoint> projectPixel(SceneCamera camera, LayoutRect area, Vec3 point) {
    if (area.width <= 0 || area.height <= 0) return {};
    const auto clip = project3D(camera, area.width / area.height, point);
    if (clip[3] <= 0 || clip[2] < 0 || clip[2] > clip[3]) return {};
    const LayoutPoint pixel{area.x + (1. + clip[0] / clip[3]) * area.width / 2, area.y + (1. - clip[1] / clip[3]) * area.height / 2};
    return docking::contains(area, pixel) ? std::optional{pixel} : std::nullopt;
}

std::optional<EntityId> pick3D(std::span<const SceneBox> boxes, SceneCamera camera, LayoutRect area, LayoutPoint point) {
    if (!docking::contains(area, point)) return {};
    const auto view = basis(camera);
    const double x = (2 * (point.x - area.x) / area.width - 1) * area.width / area.height * tangent;
    const double y = (1 - 2 * (point.y - area.y) / area.height) * tangent;
    const auto direction = view.forward + view.right * x + view.up * y;
    std::optional<EntityId> hit;
    double closest = far_plane;
    for (const auto& box : boxes) {
        if (const auto depth = intersectBox(box, view.eye, direction); depth && *depth < closest) {
            closest = *depth;
            hit = box.id;
        }
    }
    return hit;
}
} // namespace graphics_ui::example::game_editor
