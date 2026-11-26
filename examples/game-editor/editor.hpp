#pragma once

#include "../docking/win32_content.hpp"
#include "project.hpp"

namespace graphics_ui::example::game_editor {

// Logical regions used for both drawing and input, including native verification.
[[nodiscard]] LayoutRect hierarchyArea(LayoutRect pane);
[[nodiscard]] LayoutRect viewportArea(LayoutRect pane);
[[nodiscard]] LayoutRect assetArea(LayoutRect pane);
[[nodiscard]] LayoutRect propertyAxis(LayoutRect pane, std::size_t axis);
[[nodiscard]] LayoutRect visibilityButton(LayoutRect pane);
[[nodiscard]] LayoutRect assetButton(LayoutRect pane, bool assign);

class Editor final : public docking::Content {
public:
    void paint(DockPaneId pane, LayoutRect area, HDC dc, UINT dpi) const override;
    bool press(DockPaneId pane, LayoutRect area, LayoutPoint point, bool shift) override;
    void motion(LayoutPoint) override {}
    void release(LayoutPoint) override {}
    void cancel() override {}
    void wheel(DockPaneId pane, LayoutRect area, LayoutPoint point, int delta, bool zoom, bool vertical) override;
    void key(DockPaneId pane, WPARAM key) override;

    [[nodiscard]] const Session& session() const { return state; }

private:
    void selectEntity(EntityId id);
    void deleteSelected();
    void createGroup();
    void resizeHierarchy(LayoutRect region) const;
    void resizeAssets(LayoutRect region) const;
    void resizeConsole(LayoutRect region) const;

    mutable Session state;
};

} // namespace graphics_ui::example::game_editor
