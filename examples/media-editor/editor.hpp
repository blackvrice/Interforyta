#pragma once

#include "../docking/win32_content.hpp"
#include "project.hpp"

namespace graphics_ui::example::media_editor {

class Editor final : public docking::Content {
public:
    void paint(DockPaneId pane, LayoutRect area, HDC dc, UINT dpi) const override;
    bool press(DockPaneId pane, LayoutRect area, LayoutPoint point, bool shift) override;
    void motion(LayoutPoint point) override;
    void release(LayoutPoint point) override;
    void cancel() override;
    void wheel(DockPaneId pane, LayoutRect area, LayoutPoint point, int delta, bool zoom, bool vertical) override;
    void key(DockPaneId pane, WPARAM key) override;

    [[nodiscard]] const Timeline& project() const { return timeline; }
    [[nodiscard]] Frame cursor() const { return playhead; }
    [[nodiscard]] std::span<const ClipId> selected() const { return selection; }
    [[nodiscard]] double scale() const { return pixels_per_frame; }
    [[nodiscard]] Frame visibleStart() const { return origin; }

private:
    enum class Edit { scrub, move, trim_left, trim_right };
    struct Drag {
        LayoutRect grid;
        LayoutPoint start, current;
        Edit edit;
        Clip clip;
        Frame previous_playhead;
    };

    Timeline timeline = makeProject();
    std::vector<ClipId> selection{1};
    AssetId chosen_asset = 1;
    Frame origin{}, playhead = 28;
    std::size_t first_track{};
    double pixels_per_frame = 3;
    std::optional<Drag> drag;
    std::wstring status;

    [[nodiscard]] std::optional<Clip> selectedClip() const;
    [[nodiscard]] Frame frameAt(LayoutRect grid, double x) const;
    [[nodiscard]] std::size_t trackAt(LayoutRect grid, double y) const;
    void select(ClipId id, bool toggle);
    void addClip();
    bool pressTimeline(LayoutRect area, LayoutPoint point, bool shift);
    void paintTimeline(LayoutRect area, HDC dc, UINT dpi) const;
};

} // namespace graphics_ui::example::media_editor
