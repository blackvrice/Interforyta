#include "gpu_viewport.hpp"
#include "../docking/win32_host.hpp"
#include "../docking/sdk_viewport_child.hpp"

namespace graphics_ui::example::game_editor {
namespace {
constexpr RenderColor background{17, 24, 35, 255};
constexpr wchar_t class_name[] = L"GraphicsUIGameDepthViewport";

LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM key, LPARAM data) {
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_PAINT) {
        PAINTSTRUCT update{};
        BeginPaint(hwnd, &update);
        EndPaint(hwnd, &update);
        return 0;
    }
    return DefWindowProcW(hwnd, message, key, data);
}

ATOM registerViewport() {
    WNDCLASSW type{};
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpfnWndProc = procedure;
    type.lpszClassName = class_name;
    return RegisterClassW(&type);
}

template<class T>
T must(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

sdk::ViewportImage renderScene(sdk::Renderer& renderer, const Scene& scene, SceneCamera camera, std::uint32_t width, std::uint32_t height) {
    std::vector<sdk::ViewportVertex3D> vertices;
    std::vector<std::uint32_t> indices;
    const auto boxes = sceneBoxes(scene);
    vertices.reserve(boxes.size() * 24);
    indices.reserve(boxes.size() * 36);
    constexpr std::array<std::array<int, 4>, 6> faces{{{{0,1,3,2}}, {{4,6,7,5}}, {{0,4,5,1}}, {{2,3,7,6}}, {{0,2,6,4}}, {{1,5,7,3}}}};
    constexpr std::array light{1., .6, .82, .52, .74, .9};
    for (const auto& box : boxes) {
        std::array<std::array<float, 4>, 8> corners;
        for (std::size_t index = 0; index < corners.size(); ++index) {
            corners[index] = project3D(camera, static_cast<double>(width) / height,
                {box.center.x + ((index & 1) ? box.radius : -box.radius), box.center.y + ((index & 2) ? box.radius : -box.radius),
                 box.center.z + ((index & 4) ? box.radius : -box.radius)});
        }
        for (std::size_t face = 0; face < faces.size(); ++face) {
            const auto channel = [&](std::uint8_t value) {
                const auto selection = box.id == scene.selection() ? 1.15 : 1.;
                return static_cast<std::uint8_t>(std::min(255., std::round(value * light[face] * selection)));
            };
            const RenderColor color{channel(box.color.red), channel(box.color.green), channel(box.color.blue), 255};
            const auto first = static_cast<std::uint32_t>(vertices.size());
            for (const auto index : faces[face]) {
                const auto& clip = corners[index];
                vertices.push_back({clip[0], clip[1], clip[2], clip[3], color});
            }
            for (const auto index : {0U, 1U, 2U, 0U, 2U, 3U}) indices.push_back(first + index);
        }
    }
    return must(renderer.renderDepthViewport(vertices, indices, {width, height, sdk::Format::rgba8_unorm, background}));
}
} // namespace

GpuViewport::~GpuViewport() { detach(); }

void GpuViewport::detach() noexcept {
    if (!child) return;
    if (renderer && !renderer->detachSurface()) {
        image.reset();
        renderer.reset();
    }
    DestroyWindow(child);
    child = parent_window = nullptr;
    bounds = {};
}

void GpuViewport::release(HWND window) noexcept {
    if (window == root_window) {
        detach();
        image.reset();
        renderer.reset();
        root_window = nullptr;
    } else if (window == parent_window) {
        try { park(); }
        catch (...) { detach(); }
    }
}

void GpuViewport::park() {
    if (!child) return;
    if (parent_window != root_window || (GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE)) {
        must(renderer->retireSurfaceFrames());
        docking::win32::moveViewportChild(child, root_window);
        parent_window = root_window;
    }
}

bool GpuViewport::place(HWND parent, RECT rectangle) {
    const auto w = static_cast<std::uint32_t>(rectangle.right - rectangle.left);
    const auto h = static_cast<std::uint32_t>(rectangle.bottom - rectangle.top);
    const bool reparent = child && parent != parent_window;
    bool changed = false;
    if (!child) {
        if (!renderer) renderer = must(sdk::Renderer::create(options));
        static const auto type = registerViewport();
        require(type != 0, "Register 3D viewport child window");
        const auto window = CreateWindowExW(0, class_name, nullptr, WS_CHILD | WS_DISABLED, rectangle.left, rectangle.top,
            static_cast<int>(w), static_cast<int>(h), parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(window != nullptr, "Create 3D viewport child");
        try { must(renderer->attachSurface({window, w, h})); }
        catch (...) { DestroyWindow(window); throw; }
        child = window;
        parent_window = parent;
        changed = true;
    } else {
        if (reparent) {
            must(renderer->retireSurfaceFrames());
            docking::win32::moveViewportChild(child, parent);
            parent_window = parent;
        }
        changed = reparent || !(GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE);
        if (w != static_cast<std::uint32_t>(bounds.right - bounds.left) || h != static_cast<std::uint32_t>(bounds.bottom - bounds.top)) {
            must(renderer->resizeSurface(w, h));
            changed = true;
        }
        if (changed || !EqualRect(&rectangle, &bounds))
            require(SetWindowPos(child, nullptr, rectangle.left, rectangle.top, static_cast<int>(w), static_cast<int>(h),
                SWP_NOACTIVATE | SWP_NOZORDER) != 0, "Place 3D viewport child");
    }
    bounds = rectangle;
    return changed;
}

sdk::DisplayListOptions GpuViewport::display() const {
    return {1., sdk::ViewportLayer{*image, {0, 0, static_cast<double>(width), static_cast<double>(height)}}};
}

void GpuViewport::refresh(HWND root, std::optional<docking::NativePane> pane, LayoutRect region, const Scene& scene, SceneCamera camera) {
    root_window = root;
    namespace native = docking::win32;
    const auto rectangle = pane ? native::pixels(region, pane->dpi) : RECT{};
    try {
        if (!pane || rectangle.right <= rectangle.left || rectangle.bottom <= rectangle.top) {
            park();
            return;
        }
        const auto w = static_cast<std::uint32_t>(rectangle.right - rectangle.left), h = static_cast<std::uint32_t>(rectangle.bottom - rectangle.top);
        const auto replaced = place(pane->parent, rectangle);
        const auto dirty = !image || width != w || height != h || scene_revision != scene.revision() || rendered_camera != camera;
        if (dirty) {
            image = renderScene(*renderer, scene, camera, w, h);
            width = w;
            height = h;
            scene_revision = scene.revision();
            rendered_camera = camera;
        }
        if (dirty || replaced) {
            ShowWindow(child, SW_SHOWNOACTIVATE);
            if (baseline_frames) baseline_frames->push_back(baseline::present(*renderer, {}, background, display()));
            else (void)must(renderer->presentSurface({}, background, display()));
            ++present_count;
        }
        feedback.clear();
    } catch (const std::exception& error) {
        detach();
        image.reset();
        const std::string_view reason = error.what();
        feedback = L"3D viewport unavailable · " + std::wstring(reason.begin(), reason.end());
    }
}

sdk::FrameTicket GpuViewport::capture() {
    require(child && image && (GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE), "Capture needs an active 3D viewport");
    return must(renderer->submitSurfaceFrame({}, background, display()));
}
} // namespace graphics_ui::example::game_editor
