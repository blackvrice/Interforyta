#pragma once

#include "../docking/win32_content.hpp"
#include "project.hpp"

namespace graphics_ui::example::media_editor {

#ifdef GUI_MEDIA_VIDEO
class VideoPreview;
#endif

class Editor final : public docking::Content {
public:
#ifdef GUI_MEDIA_VIDEO
    explicit Editor(VideoPreview* video = nullptr) : timeline(makeProject(video != nullptr)), playhead(video ? 12 : 28), video_preview(video) {}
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
    [[nodiscard]] std::optional<Clip> clipAtPlayhead() const;
    [[nodiscard]] Frame frameAt(LayoutRect grid, double x) const;
    [[nodiscard]] std::size_t trackAt(LayoutRect grid, double y) const;
    void select(ClipId id, bool toggle);
    void addClip();
    bool pressTimeline(LayoutRect area, LayoutPoint point, bool shift);
    void paintTimeline(LayoutRect area, HDC dc, UINT dpi) const;
#ifdef GUI_MEDIA_VIDEO
    VideoPreview* const video_preview;
#endif
};

} // namespace graphics_ui::example::media_editor
