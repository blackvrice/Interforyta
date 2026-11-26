#pragma once

#include "../docking/win32_content.hpp"
#include "project.hpp"
#include "node_graph.hpp"
#include "scene_view.hpp"

namespace graphics_ui::example::game_editor {

// Logical regions used for both drawing and input, including native verification.
[[nodiscard]] LayoutRect hierarchyArea(LayoutRect pane);
[[nodiscard]] LayoutRect viewportArea(LayoutRect pane);
[[nodiscard]] LayoutRect assetArea(LayoutRect pane);
[[nodiscard]] LayoutRect propertyAxis(LayoutRect pane, std::size_t axis);
[[nodiscard]] LayoutRect visibilityButton(LayoutRect pane);
[[nodiscard]] LayoutRect assetButton(LayoutRect pane, bool assign);
[[nodiscard]] LayoutRect graphArea(LayoutRect pane);

#ifdef GUI_GAME_3D
class GpuViewport;
#endif

class Editor final : public docking::Content {
public:
#ifdef GUI_GAME_3D
    explicit Editor(GpuViewport* gpu = nullptr) : viewport(gpu) {}
    DockPaneId nativePane() const noexcept override;
    void refreshNativePane(HWND root, std::optional<docking::NativePane> pane) override;
    void releaseNativePane(HWND surface) noexcept override;
#endif
    void paint(DockPaneId pane, LayoutRect area, HDC dc, UINT dpi) const override;
    bool press(DockPaneId pane, LayoutRect area, LayoutPoint point, bool shift) override;
    void motion(LayoutPoint point) override;
    void release(LayoutPoint point) override;
    void cancel() override;
    void wheel(DockPaneId pane, LayoutRect area, LayoutPoint point, int delta, bool zoom, bool vertical) override;
    void key(DockPaneId pane, WPARAM key) override;

    [[nodiscard]] const Session& session() const { return state; }
    [[nodiscard]] const NodeGraph& nodeGraph() const { return graph; }
    [[nodiscard]] SceneCamera sceneCamera() const { return camera_state; }

private:
    void selectEntity(EntityId id);
    void deleteSelected();
    void createGroup();
    void resizeHierarchy(LayoutRect region) const;
    void resizeAssets(LayoutRect region) const;
    void resizeConsole(LayoutRect region) const;

    mutable Session state;
    NodeGraph graph;
    SceneCamera camera_state;
    struct SceneGesture { LayoutRect region; LayoutPoint start; SceneCamera original; bool moved{}; };
    std::optional<SceneGesture> scene_gesture;
    bool graph_gesture{};
#ifdef GUI_GAME_3D
    GpuViewport* const viewport;
#endif
};

} // namespace graphics_ui::example::game_editor
