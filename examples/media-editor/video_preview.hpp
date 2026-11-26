#pragma once

#include "../docking/win32_content.hpp"
#include "video_decode.hpp"

#include <graphics-ui/sdk/renderer.hpp>
#include "../sdk/product_baseline.hpp"

namespace graphics_ui::example::media_editor {

class VideoPreview {
public:
    VideoPreview(std::filesystem::path file, sdk::Options options) : input(std::move(file)), options(options) {}
    ~VideoPreview();

    void refresh(HWND root, std::optional<docking::NativePane> pane, LayoutRect image_area, std::optional<VideoKey> key);
    void release(HWND surface) noexcept;
    [[nodiscard]] std::wstring_view status() const { return message; }

    // Verification collects backbuffer tickets without changing the normal presentation path.
    [[nodiscard]] HWND window() const { return child; }
    [[nodiscard]] std::optional<VideoKey> displayed() const { return presented; }
    [[nodiscard]] std::int64_t timestamp() const { return presented_timestamp; }
    [[nodiscard]] std::uint64_t presentations() const { return present_count; }
    [[nodiscard]] sdk::Renderer& device() const { return *renderer; }
    [[nodiscard]] sdk::FrameTicket capture();
    void setBaselineFrames(std::vector<baseline::Frame>* frames) noexcept { baseline_frames = frames; }

private:
    void detach() noexcept;
    void park();
    void place(HWND parent, RECT box);
    [[nodiscard]] sdk::DisplayListOptions displayOptions() const;

    const std::filesystem::path input;
    const sdk::Options options;
    std::vector<baseline::Frame>* baseline_frames{};
    HWND root_window{}, parent_window{}, child{};
    RECT bounds{};
    std::unique_ptr<DecodeWorker> decoder;
    std::unique_ptr<sdk::Renderer> renderer;
    std::optional<VideoKey> requested, presented;
    std::optional<sdk::ViewportImage> image;
    std::uint32_t image_width{}, image_height{};
    std::int64_t presented_timestamp{};
    std::uint64_t present_count{};
    std::wstring message;
};

} // namespace graphics_ui::example::media_editor
