#include "video_preview.hpp"
#include "../docking/win32_host.hpp"
#include "../docking/sdk_viewport_child.hpp"

namespace graphics_ui::example::media_editor {
namespace {
constexpr core::RenderColor black{0, 0, 0, 255};
constexpr wchar_t video_class[] = L"GraphicsUIMediaVideoSurface";

LRESULT CALLBACK videoProcedure(HWND hwnd, UINT message, WPARAM key, LPARAM data) {
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_PAINT) {
        PAINTSTRUCT update{};
        BeginPaint(hwnd, &update);
        EndPaint(hwnd, &update);
        return 0;
    }
    return DefWindowProcW(hwnd, message, key, data);
}

ATOM registerVideoClass() {
    WNDCLASSW type{};
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpfnWndProc = videoProcedure;
    type.lpszClassName = video_class;
    return RegisterClassW(&type);
}

template<class T>
T must(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}
} // namespace

VideoPreview::~VideoPreview() {
    decoder.reset();
    detach();
}

void VideoPreview::detach() noexcept {
    if (!child) return;
    if (renderer && !renderer->detachSurface()) {
        image.reset();
        renderer.reset();
    }
    DestroyWindow(child);
    child = parent_window = nullptr;
    bounds = {};
    presented.reset();
}

void VideoPreview::release(HWND surface) noexcept {
    if (surface == root_window) {
        decoder.reset();
        root_window = nullptr;
        requested.reset();
        image.reset();
        detach();
        renderer.reset();
    } else if (surface == parent_window) {
        try { park(); }
        catch (...) { detach(); }
    }
}

void VideoPreview::park() {
    if (!child) return;
    if (parent_window != root_window || presented) {
        must(renderer->retireSurfaceFrames());
        docking::win32::moveViewportChild(child, root_window);
        parent_window = root_window;
        presented.reset();
    }
}

void VideoPreview::place(HWND parent, RECT box) {
    const auto width = static_cast<std::uint32_t>(box.right - box.left);
    const auto height = static_cast<std::uint32_t>(box.bottom - box.top);
    const bool reparent = child && parent != parent_window;
    if (!child) {
        if (!renderer) renderer = must(sdk::Renderer::create(options));
        static const auto type = registerVideoClass();
        require(type != 0, "Register the video host child window");
        const auto new_child = CreateWindowExW(0, video_class, nullptr, WS_CHILD | WS_DISABLED,
            box.left, box.top, static_cast<int>(width), static_cast<int>(height), parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(new_child != nullptr, "Create the video host child window");
        try {
            must(renderer->attachSurface({new_child, width, height}));
        } catch (...) {
            DestroyWindow(new_child);
            throw;
        }
        child = new_child;
        parent_window = parent;
    } else {
        if (reparent) {
            must(renderer->retireSurfaceFrames());
            docking::win32::moveViewportChild(child, parent);
            parent_window = parent;
            presented.reset();
        }
        if (box.right - box.left != bounds.right - bounds.left || box.bottom - box.top != bounds.bottom - bounds.top) {
            must(renderer->resizeSurface(width, height));
            presented.reset();
        }
        if (reparent || !(GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE) || !EqualRect(&box, &bounds))
            require(SetWindowPos(child, nullptr, box.left, box.top, static_cast<int>(width), static_cast<int>(height),
                                 SWP_NOACTIVATE | SWP_NOZORDER) != 0, "Position the video host child window");
    }
    bounds = box;
}

sdk::DisplayListOptions VideoPreview::displayOptions() const {
    const double width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
    const double scale = std::min(width / image_width, height / image_height);
    const double drawn_width = image_width * scale, drawn_height = image_height * scale;
    return {1., sdk::ViewportLayer{*image, {(width - drawn_width) / 2., (height - drawn_height) / 2., drawn_width, drawn_height}}};
}

void VideoPreview::refresh(HWND root, std::optional<docking::NativePane> pane, LayoutRect image_area, std::optional<VideoKey> key) {
    namespace native = docking::win32;
    root_window = root;
    const auto box = pane ? native::pixels(image_area, pane->dpi) : RECT{};
    if (!pane || box.left >= box.right || box.top >= box.bottom) key.reset();

    try {
        if (key != requested) {
            if (!key && child) must(renderer->retireSurfaceFrames());
            requested = key;
            image.reset();
            presented.reset();
            if (child) ShowWindow(child, SW_HIDE);
            if (key && !decoder) decoder = std::make_unique<DecodeWorker>(input, root);
            if (decoder) decoder->request(key);
            message = key ? L"Decoding video…" : L"";
        }
        if (!requested) {
            park();
            return;
        }
        if (const auto result = decoder ? decoder->take() : std::nullopt) {
            if (result->key == requested) {
                if (!result->frame) {
                    message = result->error.empty() ? L"No frame at this source time" :
                        L"Video unavailable · " + std::wstring(result->error.begin(), result->error.end());
                } else {
                    if (!renderer) renderer = must(sdk::Renderer::create(options));
                    const auto& frame = *result->frame;
                    image = must(renderer->uploadViewport({frame.width, frame.height, sdk::Format::rgba8_unorm,
                                                          static_cast<std::size_t>(frame.width) * 4, frame.pixels}));
                    image_width = frame.width;
                    image_height = frame.height;
                    presented_timestamp = frame.timestamp;
                }
            }
        }
        if (!image) return;
        place(pane->parent, box);
        if (presented != requested) {
            ShowWindow(child, SW_SHOWNOACTIVATE);
            if (baseline_frames) baseline_frames->push_back(baseline::present(*renderer, {}, black, displayOptions()));
            else (void)must(renderer->presentSurface({}, black, displayOptions()));
            ++present_count;
            presented = requested;
            message.clear();
        }
    } catch (const std::exception& failure) {
        detach();
        image.reset();
        const std::string_view reason = failure.what();
        message = L"Video unavailable · " + std::wstring(reason.begin(), reason.end());
    }
}

sdk::FrameTicket VideoPreview::capture() {
    require(child && image && presented, "Video capture needs a displayed frame");
    return must(renderer->submitSurfaceFrame({}, black, displayOptions()));
}

} // namespace graphics_ui::example::media_editor
