#pragma once

#include "../docking/win32_content.hpp"
#include "scene_view.hpp"
#include <graphics-ui/sdk/renderer.hpp>
#include "../sdk/product_baseline.hpp"

namespace graphics_ui::example::game_editor {

class GpuViewport {
public:
    explicit GpuViewport(sdk::Options options) : options(options) {}
    ~GpuViewport();
    void refresh(HWND root, std::optional<docking::NativePane> pane, LayoutRect region, const Scene& scene, SceneCamera camera);
    void release(HWND window) noexcept;
    [[nodiscard]] std::wstring_view status() const { return feedback; }
    [[nodiscard]] HWND window() const { return child; }
    [[nodiscard]] std::uint64_t presentations() const { return present_count; }
    [[nodiscard]] sdk::Renderer& device() const { return *renderer; }
    [[nodiscard]] sdk::FrameTicket capture();
    void setBaselineFrames(std::vector<baseline::Frame>* frames) noexcept { baseline_frames = frames; }

private:
    void detach() noexcept;
    void park();
    bool place(HWND parent, RECT rectangle);
    [[nodiscard]] sdk::DisplayListOptions display() const;
    const sdk::Options options;
    std::vector<baseline::Frame>* baseline_frames{};
    HWND root_window{}, parent_window{}, child{};
    RECT bounds{};
    std::unique_ptr<sdk::Renderer> renderer;
    std::optional<sdk::ViewportImage> image;
    std::uint32_t width{}, height{};
    std::uint64_t scene_revision{}, present_count{};
    SceneCamera rendered_camera;
    std::wstring feedback;
};

} // namespace graphics_ui::example::game_editor
