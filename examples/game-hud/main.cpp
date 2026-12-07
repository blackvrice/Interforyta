#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <windowsx.h>
#include <psapi.h>

#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/game_runtime.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace graphics_ui;

constexpr core::FontId kHudFont = 1;

// Windows XInput 동적 로드 브리지(외부 XInput 라이브러리 링크 의존성 없이 런타임 감지).
struct Win32XInputGamepad {
    struct State {
        DWORD packet_number{};
        WORD buttons{};
        BYTE left_trigger{};
        BYTE right_trigger{};
        SHORT thumb_lx{};
        SHORT thumb_ly{};
        SHORT thumb_rx{};
        SHORT thumb_ry{};
    };
    using GetStateFn = DWORD(WINAPI*)(DWORD, State*);

    HMODULE dll{};
    GetStateFn get_state{};
    WORD prev_buttons{};

    Win32XInputGamepad() {
        dll = LoadLibraryA("xinput1_4.dll");
        if (!dll) dll = LoadLibraryA("xinput9_1_0.dll");
        if (dll) {
            get_state = reinterpret_cast<GetStateFn>(GetProcAddress(dll, "XInputGetState"));
        }
    }
    ~Win32XInputGamepad() {
        if (dll) FreeLibrary(dll);
    }

    [[nodiscard]] bool available() const noexcept { return get_state != nullptr; }

    [[nodiscard]] bool pollFirstConnected(WORD& out_buttons) const noexcept {
        if (!get_state) return false;
        for (DWORD idx = 0; idx < 4; ++idx) {
            State st{};
            if (get_state(idx, &st) == ERROR_SUCCESS) {
                out_buttons = st.buttons;
                return true;
            }
        }
        return false;
    }

    // 연결된 물리 게임패드의 엣지 트리거 입력을 GameRuntimeHost로 전달한다.
    bool dispatchToHost(core::GameRuntimeHost& host, const std::vector<core::ResolvedHudWidget>* layout_hint) {
        WORD cur = 0;
        if (!pollFirstConnected(cur)) {
            prev_buttons = 0;
            return false;
        }
        const WORD pressed = static_cast<WORD>(cur & ~prev_buttons);
        const WORD released = static_cast<WORD>(~cur & prev_buttons);
        prev_buttons = cur;

        constexpr WORD kDpadUp = 0x0001;
        constexpr WORD kDpadDown = 0x0002;
        constexpr WORD kDpadLeft = 0x0004;
        constexpr WORD kDpadRight = 0x0008;
        constexpr WORD kStart = 0x0010;
        constexpr WORD kButtonA = 0x1000;
        constexpr WORD kButtonB = 0x2000;

        bool changed = false;
        if (pressed & kStart) {
            const auto next = (host.inputOwner() == core::GameInputOwner::gui_overlay)
                                  ? core::GameInputOwner::game_world
                                  : core::GameInputOwner::gui_overlay;
            (void)host.setInputOwner(next);
            changed = true;
        }
        auto handleEdge = [&](WORD bit, core::GamepadKey key) {
            if (pressed & bit) {
                (void)host.pressGamepadKey(key);
                (void)host.handleGamepadKey(key, layout_hint);
                changed = true;
            }
            if (released & bit) {
                (void)host.releaseGamepadKey(key);
                changed = true;
            }
        };
        handleEdge(kDpadUp, core::GamepadKey::dpad_up);
        handleEdge(kDpadDown, core::GamepadKey::dpad_down);
        handleEdge(kDpadLeft, core::GamepadKey::dpad_left);
        handleEdge(kDpadRight, core::GamepadKey::dpad_right);
        handleEdge(kButtonA, core::GamepadKey::confirm);
        handleEdge(kButtonB, core::GamepadKey::cancel);
        return changed;
    }
};

core::HudDocumentSpec makeSampleHudDocument() {
    core::HudDocumentSpec doc;
    doc.widgets = {
        core::HudWidgetSpec{"hp-bar", "ProgressBar", "HP 82 / 100", "hud.hp", 64u * 1024u, core::HudAnchor::top_left, 12.0, 12.0, 260.0, 28.0, false, false, 0.82},
        core::HudWidgetSpec{"mp-bar", "ProgressBar", "MP 55 / 100", "hud.mp", 64u * 1024u, core::HudAnchor::top_left, 12.0, 48.0, 220.0, 22.0, false, false, 0.55},
        core::HudWidgetSpec{"minimap", "Panel", "MINIMAP (N)", "hud.map", 256u * 1024u, core::HudAnchor::top_right, 12.0, 12.0, 160.0, 120.0, false, false, 1.0},
        core::HudWidgetSpec{"slot-1", "Button", "[1] Attack", std::nullopt, 0, core::HudAnchor::bottom_center, -140.0, 16.0, 124.0, 40.0, true, true, 1.0},
        core::HudWidgetSpec{"slot-2", "Button", "[2] Skill", std::nullopt, 0, core::HudAnchor::bottom_center, 0.0, 16.0, 124.0, 40.0, true, true, 1.0},
        core::HudWidgetSpec{"slot-3", "Button", "[3] Potion", std::nullopt, 0, core::HudAnchor::bottom_center, 140.0, 16.0, 124.0, 40.0, true, true, 1.0},
    };
    // 좁은 세로 화면(폭 <= 800)에서는 미니맵을 컴팩트 크기로 축소하는 반응형 규칙
    doc.responsive_rules.push_back(core::HudResponsiveRule{
        "minimap", std::nullopt, 800.0, std::nullopt, std::nullopt, true, core::HudAnchor::top_right, 8.0, 8.0, 112.0, 84.0});
    return doc;
}

class NativeGameHudApp {
public:
    bool init(bool use_warp, bool presentation_mode) {
        core::GameRuntimeCapabilities caps;
        caps.allowed_assets = {"hud.hp", "hud.mp", "hud.map"};
        caps.allowed_events = {"slot_activate", "damage_taken"};
        core::GameUiBudget budget;
        budget.max_nodes = 32;
        budget.max_texture_bytes = 2u * 1024u * 1024u;
        budget.max_event_queue = 16;
        budget.max_events_per_frame = 4;

        auto h = core::GameRuntimeHost::create(caps, budget);
        if (!h) return false;
        host_ = std::move(*h);
        if (!host_->mountDocument(makeSampleHudDocument())) return false;

        sdk::Options opts;
        (void)presentation_mode;
        opts.backend = sdk::Backend::d3d12;
        opts.adapter_class = use_warp ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
        // SdkRenderer는 offscreen 옵션으로 생성한 뒤 attachSurface()로 Win32 SwapChain을 연결한다.
        opts.surface = sdk::SurfaceKind::offscreen;
        opts.validation = use_warp;
        opts.allow_concurrent_resource_creation = true;
        auto rend = sdk::Renderer::create(opts);
        if (!rend && !use_warp) {
            opts.adapter_class = sdk::AdapterClass::software;
            rend = sdk::Renderer::create(opts);
        }
        if (!rend) {
            std::cerr << "SdkRenderer::create failed: " << rend.error().message << "\n";
            return false;
        }
        renderer_ = std::move(*rend);
        if (!renderer_->registerFont(kHudFont, "Segoe UI")) return false;
        return true;
    }

    sdk::Result<sdk::ViewportImage> render3dScene(std::uint32_t width, std::uint32_t height, float angle_rad) {
        const float c = std::cos(angle_rad);
        const float s = std::sin(angle_rad);
        // 3D 깊이 테스트 검증을 위한 두 교차 컬러 삼각형 (NDC 클립 공간)
        const std::array<sdk::ViewportVertex3D, 6> verts{{
            {-0.55f * c, -0.45f, 0.35f, 1.0f, {64, 156, 255, 255}},
            {0.55f * c, -0.45f, 0.35f, 1.0f, {32, 210, 170, 255}},
            {0.0f, 0.55f, 0.35f, 1.0f, {245, 200, 90, 255}},
            {-0.45f, 0.35f, 0.55f - 0.15f * s, 1.0f, {235, 92, 110, 255}},
            {0.45f, 0.35f, 0.55f + 0.15f * s, 1.0f, {178, 108, 245, 255}},
            {0.0f, -0.55f, 0.45f, 1.0f, {255, 162, 72, 255}},
        }};
        const std::array<std::uint32_t, 6> indices{{0, 1, 2, 3, 4, 5}};
        return renderer_->renderDepthViewport(
            verts,
            indices,
            sdk::OffscreenTarget{width, height, sdk::Format::rgba8_unorm, {18, 24, 38, 255}});
    }

    core::Result<core::DisplayList> buildHudDisplayList(
        const core::HudViewportSpec& vp,
        std::vector<core::ResolvedHudWidget>& out_layout) {
        auto layout_res = host_->resolveLayout(vp);
        if (!layout_res) return std::unexpected(layout_res.error());
        out_layout = std::move(*layout_res);

        auto tree_res = core::ComponentTree::create();
        if (!tree_res) return std::unexpected(tree_res.error());
        auto& tree = **tree_res;
        if (!tree.commit(std::array<core::ComponentSpec, 1>{{{std::nullopt, 1, 1}}})) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        const auto snap = tree.snapshot();
        if (!snap || snap->components.empty()) return std::unexpected(core::ErrorCode::evaluation_failed);
        const core::ComponentHandle root = snap->components.front().handle;

        core::LayoutStyle root_style;
        root_style.kind = core::LayoutKind::leaf;
        root_style.preferred_width = vp.width;
        root_style.preferred_height = vp.height;
        const std::array<core::LayoutNode, 1> inputs{{core::LayoutNode{root, root_style}}};
        const auto measured = core::measureLayout(*snap, inputs, core::LayoutConstraints{0, vp.width, 0, vp.height});
        if (!measured) return std::unexpected(measured.error());
        const auto frame = core::arrangeLayout(*measured, core::LayoutPoint{0, 0});
        if (!frame) return std::unexpected(frame.error());

        std::vector<core::DrawCommand> draws;

        // Safe Area 경계 표시(얇은 반투명 가이드)
        const double sx = vp.safe_left;
        const double sy = vp.safe_top;
        const double sw = vp.width - vp.safe_left - vp.safe_right;
        const double sh = vp.height - vp.safe_top - vp.safe_bottom;
        const core::RenderColor safe_col{255, 255, 255, 36};
        draws.push_back(core::FillRect{{sx, sy, sw, 1.0}, safe_col});
        draws.push_back(core::FillRect{{sx, sy + sh - 1.0, sw, 1.0}, safe_col});
        draws.push_back(core::FillRect{{sx, sy, 1.0, sh}, safe_col});
        draws.push_back(core::FillRect{{sx + sw - 1.0, sy, 1.0, sh}, safe_col});

        for (const auto& w : out_layout) {
            if (w.tag == "ProgressBar") {
                draws.push_back(core::FillRect{w.bounds, {18, 22, 30, 215}});
                const core::RenderColor fill = (w.id == "hp-bar") ? core::RenderColor{220, 62, 72, 235}
                                                                  : core::RenderColor{52, 132, 235, 235};
                draws.push_back(core::FillRect{
                    {w.bounds.x + 2, w.bounds.y + 2, std::max(0.0, (w.bounds.width - 4) * w.progress_ratio), w.bounds.height - 4},
                    fill});
                draws.push_back(core::DrawText{
                    {w.bounds.x + 8, w.bounds.y + 4, w.bounds.width - 16, w.bounds.height - 8},
                    kHudFont,
                    12.5,
                    w.text,
                    {255, 255, 255, 255}});
            } else if (w.tag == "Panel") {
                draws.push_back(core::FillRect{w.bounds, {16, 22, 34, 210}});
                draws.push_back(core::FillRect{{w.bounds.x, w.bounds.y, w.bounds.width, 2.0}, {82, 168, 255, 220}});
                draws.push_back(core::DrawText{
                    {w.bounds.x + 8, w.bounds.y + 8, w.bounds.width - 16, 20},
                    kHudFont,
                    12.0,
                    w.text,
                    {196, 222, 255, 255}});
            } else if (w.tag == "Button") {
                const core::RenderColor bg = w.focused ? core::RenderColor{46, 112, 216, 240}
                                                       : core::RenderColor{28, 34, 46, 220};
                draws.push_back(core::FillRect{w.bounds, bg});
                if (w.focused) {
                    draws.push_back(core::FillRect{{w.bounds.x - 2, w.bounds.y - 2, w.bounds.width + 4, 2}, {255, 218, 88, 255}});
                    draws.push_back(core::FillRect{{w.bounds.x - 2, w.bounds.y + w.bounds.height, w.bounds.width + 4, 2}, {255, 218, 88, 255}});
                }
                draws.push_back(core::DrawText{
                    {w.bounds.x + 10, w.bounds.y + 10, w.bounds.width - 20, 20},
                    kHudFont,
                    13.0,
                    w.text,
                    {255, 255, 255, 255}});
            }
        }

        // World-space 3D UI 앵커 투영·오클루전 판정 및 렌더링
        const std::array<core::WorldUiAnchorSpec, 3> world_anchors{{
            {"enemy-boss", "BOSS Lv.42 [E]", 0.0, 0.25, 0.25, 160.0, 30.0, true, true},
            {"hidden-chest", "Hidden Chest", 0.0, 0.0, 0.78, 140.0, 28.0, true, true},
            {"behind-cam", "Behind Camera", 0.0, 0.0, -0.5, 120.0, 24.0, true, true},
        }};
        core::WorldCameraMatrix cam;
        cam.viewport_width = vp.width;
        cam.viewport_height = vp.height;
        const auto world_ui = host_->projectWorldUi(
            world_anchors,
            cam,
            [](double, double) -> std::optional<double> { return 0.40; }); // 3D 피라미드 표면 깊이 0.40
        if (world_ui) {
            last_world_ui_ = *world_ui;
            for (const auto& wi : *world_ui) {
                if (!wi.visible || wi.occluded) continue;
                draws.push_back(core::FillRect{wi.screen_bounds, {18, 20, 28, 225}});
                draws.push_back(core::FillRect{{wi.screen_bounds.x, wi.screen_bounds.y, wi.screen_bounds.width, 2.0}, {244, 112, 103, 255}});
                draws.push_back(core::DrawText{
                    {wi.screen_bounds.x + 8, wi.screen_bounds.y + 6, wi.screen_bounds.width - 16, wi.screen_bounds.height - 10},
                    kHudFont,
                    12.5,
                    wi.label,
                    {255, 240, 220, 255}});
            }
        }

        const std::string owner_banner =
            std::string("Input Owner: ") +
            (host_->inputOwner() == core::GameInputOwner::gui_overlay ? "GUI OVERLAY (Gamepad)" : "GAME WORLD") +
            "  |  " + last_note_;
        draws.push_back(core::DrawText{{sx + 10, sy + sh - 22, sw - 20, 18}, kHudFont, 12.0, owner_banner, {220, 232, 250, 255}});

        const std::array<core::RenderNode, 1> rnodes{{core::RenderNode{root, true, draws}}};
        return core::buildDisplayList(*frame, rnodes);
    }

    core::GameRuntimeHost& host() noexcept { return *host_; }
    sdk::Renderer& renderer() noexcept { return *renderer_; }
    const std::vector<core::ResolvedWorldUiItem>& lastWorldUi() const noexcept { return last_world_ui_; }
    void setNote(std::string note) { last_note_ = std::move(note); }

private:
    std::string last_note_{"Tab=GUI Focus, Arrows=D-Pad, Enter=Confirm, Esc=Game"};
    std::vector<core::ResolvedWorldUiItem> last_world_ui_;
    std::unique_ptr<core::GameRuntimeHost> host_;
    std::unique_ptr<sdk::Renderer> renderer_;
};

int runOffscreenVerification(bool use_warp) {
    // 1. Data-only 권한 거부 검증 (네이티브 코드/파일/네트워크)
    {
        core::GameRuntimeCapabilities bad_caps;
        bad_caps.request_native_code = true;
        if (core::GameRuntimeHost::create(bad_caps) != std::unexpected(core::ErrorCode::evaluation_failed)) return 1;
        bad_caps.request_native_code = false;
        bad_caps.request_filesystem = true;
        if (core::GameRuntimeHost::create(bad_caps) != std::unexpected(core::ErrorCode::evaluation_failed)) return 1;
        bad_caps.request_filesystem = false;
        bad_caps.request_network = true;
        if (core::GameRuntimeHost::create(bad_caps) != std::unexpected(core::ErrorCode::evaluation_failed)) return 1;
    }

    NativeGameHudApp app;
    if (!app.init(use_warp, false)) return 1;

    // 2. 예산 초과 및 미허용 태그/에셋 거부 시 기존 마운트 HUD 원자적 롤백 검증
    const std::uint64_t orig_rev = app.host().mountRevision();
    const std::size_t orig_nodes = app.host().nodeCount();
    {
        core::HudDocumentSpec oversized;
        for (int i = 0; i < 40; ++i) {
            oversized.widgets.push_back(core::HudWidgetSpec{"n" + std::to_string(i), "Panel", "x"});
        }
        if (app.host().mountDocument(oversized) != std::unexpected(core::ErrorCode::limit_exceeded)) return 1;

        core::HudDocumentSpec bad_asset = makeSampleHudDocument();
        bad_asset.widgets[0].asset_id = "forbidden.asset";
        if (app.host().mountDocument(bad_asset) != std::unexpected(core::ErrorCode::evaluation_failed)) return 1;

        core::HudDocumentSpec over_tex = makeSampleHudDocument();
        over_tex.widgets[0].texture_bytes = 8u * 1024u * 1024u;
        if (app.host().mountDocument(over_tex) != std::unexpected(core::ErrorCode::limit_exceeded)) return 1;

        if (app.host().mountRevision() != orig_rev || app.host().nodeCount() != orig_nodes) return 1;
    }

    // 3. 이벤트 화이트리스트 및 프레임당 소비 예산 검증
    if (app.host().enqueueEvent("shell_exec", "calc") != std::unexpected(core::ErrorCode::evaluation_failed)) return 1;
    for (int i = 0; i < 6; ++i) {
        if (!app.host().enqueueEvent("slot_activate", std::to_string(i))) return 1;
    }
    const auto pumped = app.host().pumpFrameEvents();
    if (!pumped || pumped->size() != 4 || app.host().pendingEventCount() != 2) return 1;

    // 4. 다중 해상도 (1280x720 16:9 및 1024x768 4:3) 실제 3D Depth Viewport + HUD D3D12 렌더링 검증
    auto render_and_check = [&](std::uint32_t w, std::uint32_t h, float angle) -> std::optional<sdk::OffscreenImage> {
        const auto vp_img = app.render3dScene(w, h, angle);
        if (!vp_img) return std::nullopt;
        core::HudViewportSpec vp{static_cast<double>(w), static_cast<double>(h), 1280.0, 720.0, 24.0, 20.0, 24.0, 20.0};
        std::vector<core::ResolvedHudWidget> layout;
        const auto dl = app.buildHudDisplayList(vp, layout);
        if (!dl) return std::nullopt;
        // 모든 위젯이 Safe Area 내부에 있는지 검증
        for (const auto& item : layout) {
            if (item.bounds.x < vp.safe_left - 0.5 || item.bounds.y < vp.safe_top - 0.5 ||
                item.bounds.x + item.bounds.width > vp.width - vp.safe_right + 0.5 ||
                item.bounds.y + item.bounds.height > vp.height - vp.safe_bottom + 0.5) {
                return std::nullopt;
            }
        }
        // HUD 빈 공간(화면 정중앙) 클릭 시 no hidden capture 확인
        if (app.host().hitTestInteractive(layout, vp.width * 0.5, vp.height * 0.5).has_value()) {
            return std::nullopt;
        }
        sdk::DisplayListOptions dl_opts;
        dl_opts.dpi_scale = 1.0;
        dl_opts.viewport = sdk::ViewportLayer{*vp_img, {0, 0, static_cast<double>(w), static_cast<double>(h)}};
        const auto out = app.renderer().render(
            *dl, sdk::OffscreenTarget{w, h, sdk::Format::rgba8_unorm, {18, 24, 38, 255}}, dl_opts);
        if (!out || !std::holds_alternative<sdk::OffscreenImage>(*out)) return std::nullopt;
        const auto& img = std::get<sdk::OffscreenImage>(*out);
        if (img.validation_errors && *img.validation_errors != 0) return std::nullopt;
        return img;
    };

    const auto img_16_9 = render_and_check(1280, 720, 0.0f);
    if (!img_16_9) return 1;

    // 4.5. World-space 3D UI 투영·오클루전·절두체 컬링·피킹 검증
    {
        bool boss_ok = false;
        bool chest_occluded = false;
        bool behind_culled = false;
        core::LayoutRect boss_rect{};
        for (const auto& wi : app.lastWorldUi()) {
            if (wi.id == "enemy-boss" && wi.visible && !wi.occluded) {
                boss_ok = true;
                boss_rect = wi.screen_bounds;
            } else if (wi.id == "hidden-chest" && wi.visible && wi.occluded) {
                chest_occluded = true;
            } else if (wi.id == "behind-cam" && !wi.visible) {
                behind_culled = true;
            }
        }
        if (!boss_ok || !chest_occluded || !behind_culled) {
            std::cerr << "World-space UI projection/occlusion/culling failed\n";
            return 1;
        }
        const auto picked = app.host().hitTestWorldUi(
            app.lastWorldUi(),
            boss_rect.x + boss_rect.width * 0.5,
            boss_rect.y + boss_rect.height * 0.5);
        if (picked != std::optional<std::string>{"enemy-boss"}) {
            std::cerr << "World-space UI picking failed\n";
            return 1;
        }
        // 오클루전된 chest 정중앙(640, 360) 클릭 시 피킹되지 않아야 함
        if (app.host().hitTestWorldUi(app.lastWorldUi(), 640.0, 360.0).has_value()) {
            std::cerr << "Occluded World-space UI must not be picked\n";
            return 1;
        }
    }

    // 5. Gamepad 포커스 소유권 전환 + D-Pad 이동 + Confirm + Cancel 반환 + D3D12 픽셀 변화 검증
    if (!app.host().setInputOwner(core::GameInputOwner::gui_overlay) ||
        app.host().focusedWidgetId() != std::optional<std::string>{"slot-1"}) return 1;
    if (!app.host().handleGamepadKey(core::GamepadKey::dpad_right) ||
        app.host().focusedWidgetId() != std::optional<std::string>{"slot-2"}) return 1;
    const auto confirmed = app.host().handleGamepadKey(core::GamepadKey::confirm);
    if (!confirmed || *confirmed != std::optional<std::string>{"slot-2"}) return 1;

    const auto img_16_9_focused = render_and_check(1280, 720, 0.4f);
    if (!img_16_9_focused) return 1;

    std::size_t changed_pixels = 0;
    for (std::size_t i = 0; i < img_16_9->pixels.size() && i < img_16_9_focused->pixels.size(); ++i) {
        if (img_16_9->pixels[i] != img_16_9_focused->pixels[i]) ++changed_pixels;
    }
    if (changed_pixels < 1000) return 1;

    // Cancel 시 game_world로 즉시 포커스 반환
    if (!app.host().handleGamepadKey(core::GamepadKey::cancel) ||
        app.host().inputOwner() != core::GameInputOwner::game_world ||
        app.host().focusedWidgetId().has_value()) return 1;

    // 4:3 해상도 (1024x768) 검증
    const auto img_4_3 = render_and_check(1024, 768, 0.2f);
    if (!img_4_3) return 1;

    // 6. v0.4.0 통합: D24S8 Stencil 비사각 미니맵 클리핑 + 4 워커 스레드 HUD 아이콘 동시 업로드
    std::size_t minimap_stencil_px = 0;
    {
        const sdk::OffscreenTarget mm_target{128, 128, sdk::Format::rgba8_unorm, {12, 16, 24, 255}};
        const std::array<sdk::GeometryVertex, 4> mm_diamond{{
            {64.0f, 12.0f, 0.0f, 0.0f, {255, 255, 255, 255}},
            {116.0f, 64.0f, 0.0f, 0.0f, {255, 255, 255, 255}},
            {64.0f, 116.0f, 0.0f, 0.0f, {255, 255, 255, 255}},
            {12.0f, 64.0f, 0.0f, 0.0f, {255, 255, 255, 255}},
        }};
        const std::array<std::uint32_t, 6> mm_idx{0, 1, 2, 0, 2, 3};
        const std::array<sdk::ModernRhiBatchItem, 2> mm_batches{{
            {{0, 0, 128, 128}, {36, 98, 148, 255}},
            {{56, 56, 16, 16}, {245, 200, 66, 255}},
        }};
        const auto mm_img = app.renderer().renderStencilClippedBatches(
            sdk::GeometryView{mm_diamond, mm_idx}, mm_batches, mm_target);
        if (!mm_img) return 1;
        for (const auto& px : mm_img->pixels) {
            if (px != mm_target.clear) ++minimap_stencil_px;
        }
        if (minimap_stencil_px < 4000) return 1;

        std::array<std::vector<core::RenderColor>, 4> icon_bufs;
        std::vector<sdk::TextureView> icon_views;
        for (std::size_t i = 0; i < 4; ++i) {
            icon_bufs[i].assign(16u * 16u, core::RenderColor{static_cast<std::uint8_t>(60 + i * 40), 180, 220, 255});
            icon_views.push_back({16, 16, sdk::Format::rgba8_unorm, 16u * 4u, std::as_bytes(std::span{icon_bufs[i]})});
        }
        auto icons = app.renderer().uploadViewportBatchConcurrent(icon_views);
        if (!icons || icons->size() != 4) return 1;
    }

    // 7. P17-11~15 확장 계약 검증:
    // 7a. Core Document restricted registry + 외부 URI 차단 + CPU/메모리 예산 롤백 + 21:9/9:16 반응형 HUD + 2D Focus Graph + Stuck Input 0
    {
        core::GameRuntimeCapabilities strict_caps;
        strict_caps.allowed_commands = {"hud.resume"};
        core::GameUiBudget strict_budget;
        strict_budget.max_nodes = 16;
        strict_budget.max_memory_bytes = 64u * 1024u;
        strict_budget.max_cpu_budget_us = 5000.0;
        auto sh = core::GameRuntimeHost::create(strict_caps, strict_budget);
        if (!sh) return 1;
        auto& h = **sh;

        // 비허용 DocumentKind::code_editor 거부
        core::Document bad_kind;
        bad_kind.nodes.push_back(core::DocumentNode{"ed", std::nullopt, core::DocumentKind::code_editor});
        if (h.mountCoreDocument(bad_kind) != std::unexpected(core::ErrorCode::evaluation_failed)) return 1;

        // 외부 URI 스킴 거부
        core::Document bad_uri;
        core::DocumentNode uri_node;
        uri_node.id = "lbl";
        uri_node.type = core::DocumentKind::text_block;
        uri_node.text = "https://external.invalid/payload";
        bad_uri.nodes.push_back(std::move(uri_node));
        if (h.mountCoreDocument(bad_uri) != std::unexpected(core::ErrorCode::evaluation_failed)) return 1;

        // 미허용 커맨드 거부
        core::Document bad_cmd;
        core::DocumentNode cmd_node;
        cmd_node.id = "btn";
        cmd_node.type = core::DocumentKind::button;
        cmd_node.command = "os.shell_exec";
        bad_cmd.nodes.push_back(std::move(cmd_node));
        if (h.mountCoreDocument(bad_cmd) != std::unexpected(core::ErrorCode::evaluation_failed)) return 1;

        // CPU 예산 초과 명시 거부
        if (h.checkCpuBudget(strict_budget.max_cpu_budget_us + 10.0) != std::unexpected(core::ErrorCode::limit_exceeded)) return 1;

        // 유효 Core Document 마운트 통과
        core::Document ok_doc;
        core::DocumentNode root_n;
        root_n.id = "root";
        root_n.type = core::DocumentKind::panel;
        core::DocumentNode btn_n;
        btn_n.id = "resume-btn";
        btn_n.parent = 0;
        btn_n.type = core::DocumentKind::button;
        btn_n.text = "Resume";
        btn_n.command = "hud.resume";
        ok_doc.nodes.push_back(std::move(root_n));
        ok_doc.nodes.push_back(std::move(btn_n));
        if (!h.mountCoreDocument(ok_doc) || h.nodeCount() != 2 || h.estimatedMemoryBytes() == 0) return 1;

        // 2D Focus Graph + Keyboard 독립성 + Overlay 닫힘 시 Stuck Input 0 검증
        if (!app.host().setInputOwner(core::GameInputOwner::gui_overlay)) return 1;
        if (!app.host().pressGamepadKey(core::GamepadKey::dpad_right)) return 1;
        if (!app.host().setPointerCapture("slot-1")) return 1;
        if (!app.host().hasStuckInput()) return 1;
        if (!app.host().handleKeyboardNavigation(core::GamepadKey::dpad_right)) return 1;
        if (app.host().lastInputSource() != core::GameInputSource::mouse_keyboard) return 1;
        if (!app.host().closeOverlay() || app.host().hasStuckInput() ||
            app.host().inputOwner() != core::GameInputOwner::game_world ||
            app.host().pressedGamepadMask() != 0u || app.host().capturedWidgetId().has_value()) {
            return 1;
        }
    }

    // 7b. 21:9 울트라와이드(2560x1080) 실제 D3D12 3D+HUD 렌더링 검증
    const auto img_21_9 = render_and_check(2560, 1080, 0.3f);
    if (!img_21_9) return 1;

    // 7c. 9:16 세로(720x1280) 반응형 HUD 규칙(minimap 축소) 검증
    {
        core::HudViewportSpec portrait_vp{720.0, 1280.0, 1280.0, 720.0, 16.0, 20.0, 16.0, 20.0};
        const auto portrait_layout = app.host().resolveLayout(portrait_vp);
        if (!portrait_layout || portrait_layout->size() != 6) return 1;
        bool minimap_compacted = false;
        for (const auto& item : *portrait_layout) {
            if (item.id == "minimap" && item.bounds.width < 110.0 && item.bounds.height < 80.0) {
                minimap_compacted = true;
            }
        }
        if (!minimap_compacted) return 1;
    }

    // 7d. Windows XInput 런타임 프로브 (물리 게임패드 연결 여부는 환경에 따라 0 또는 1+)
    Win32XInputGamepad xinput;
    WORD pad_buttons = 0;
    const bool physical_pad_connected = xinput.pollFirstConnected(pad_buttons);

    std::cout << "sdk_game_hud_warp PASS (16:9 changed_pixels=" << changed_pixels
              << ", 4:3 pixels=" << img_4_3->pixels.size()
              << ", 21:9 pixels=" << img_21_9->pixels.size()
              << ", xinput_api=" << (xinput.available() ? "ok" : "unavailable")
              << ", physical_pad=" << (physical_pad_connected ? "connected" : "none")
              << ", minimap_stencil_px=" << minimap_stencil_px
              << ", concurrent_icons=4)\n";
    return 0;
}

struct InteractiveWindowState {
    NativeGameHudApp* app{};
    std::uint32_t width{1280};
    std::uint32_t height{720};
    float angle{0.0f};
    bool dirty{true};
    bool animate_3d{true};
};

LRESULT CALLBACK hudWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<InteractiveWindowState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_NCCREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return TRUE;
        }
        case WM_SIZE:
            if (st && st->app) {
                const std::uint32_t w = LOWORD(lp);
                const std::uint32_t h = HIWORD(lp);
                if (w > 0 && h > 0) {
                    st->width = w;
                    st->height = h;
                    (void)st->app->renderer().resizeSurface(w, h);
                    st->dirty = true;
                }
            }
            return 0;
        case WM_KEYDOWN:
            if (st && st->app) {
                if (wp == VK_TAB) {
                    const auto next = (st->app->host().inputOwner() == core::GameInputOwner::game_world)
                                          ? core::GameInputOwner::gui_overlay
                                          : core::GameInputOwner::game_world;
                    (void)st->app->host().setInputOwner(next);
                    st->dirty = true;
                } else if (wp == VK_SPACE) {
                    st->animate_3d = !st->animate_3d;
                    st->dirty = true;
                } else if (wp == VK_LEFT) {
                    (void)st->app->host().handleGamepadKey(core::GamepadKey::dpad_left);
                    st->dirty = true;
                } else if (wp == VK_RIGHT) {
                    (void)st->app->host().handleGamepadKey(core::GamepadKey::dpad_right);
                    st->dirty = true;
                } else if (wp == VK_RETURN) {
                    const auto act = st->app->host().handleGamepadKey(core::GamepadKey::confirm);
                    if (act && *act) st->app->setNote("Activated " + **act);
                    st->dirty = true;
                } else if (wp == VK_ESCAPE) {
                    (void)st->app->host().handleGamepadKey(core::GamepadKey::cancel);
                    st->dirty = true;
                }
            }
            return 0;
        case WM_PAINT:
            ValidateRect(hwnd, nullptr);
            if (st) st->dirty = true;
            return 0;
        case WM_TIMER:
            if (wp == 1) {
                KillTimer(hwnd, 1);
                PostQuitMessage(0);
                return 0;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

double queryProcessCpuMs() {
    FILETIME create_ft{}, exit_ft{}, kernel_ft{}, user_ft{};
    if (!GetProcessTimes(GetCurrentProcess(), &create_ft, &exit_ft, &kernel_ft, &user_ft)) {
        return 0.0;
    }
    ULARGE_INTEGER k{}, u{};
    k.LowPart = kernel_ft.dwLowDateTime;
    k.HighPart = kernel_ft.dwHighDateTime;
    u.LowPart = user_ft.dwLowDateTime;
    u.HighPart = user_ft.dwHighDateTime;
    return static_cast<double>(k.QuadPart + u.QuadPart) / 10000.0;
}

std::uint64_t queryWorkingSetBytes() {
    PROCESS_MEMORY_COUNTERS pmc{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return 0;
    }
    return static_cast<std::uint64_t>(pmc.WorkingSetSize);
}

int runLongRunSoak(bool use_warp, std::uint32_t soak_sec) {
    using Clock = std::chrono::steady_clock;
    NativeGameHudApp app;
    if (!app.init(use_warp, true)) return 1;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = hudWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"GraphicsUIGameHudSoakWindow";
    RegisterClassExW(&wc);

    InteractiveWindowState state{&app, 1280, 720, 0.0f, true, true};
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"GraphicsUI Game HUD Soak (Hidden)",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1280, 720,
        nullptr, nullptr, wc.hInstance, &state);
    if (!hwnd) return 1;

    RECT rc{};
    GetClientRect(hwnd, &rc);
    state.width = static_cast<std::uint32_t>(std::max<LONG>(1, rc.right - rc.left));
    state.height = static_cast<std::uint32_t>(std::max<LONG>(1, rc.bottom - rc.top));
    if (!app.renderer().attachSurface(sdk::Win32Surface{hwnd, state.width, state.height})) {
        DestroyWindow(hwnd);
        return 1;
    }

    auto presentOnce = [&]() -> bool {
        const auto vp_img = app.render3dScene(state.width, state.height, state.angle);
        if (!vp_img) return false;
        core::HudViewportSpec vp{
            static_cast<double>(state.width), static_cast<double>(state.height), 1280.0, 720.0, 24.0, 20.0, 24.0, 20.0};
        std::vector<core::ResolvedHudWidget> layout;
        const auto dl = app.buildHudDisplayList(vp, layout);
        if (!dl) return false;
        sdk::DisplayListOptions dl_opts;
        dl_opts.dpi_scale = 1.0;
        dl_opts.viewport = sdk::ViewportLayer{*vp_img, {0, 0, static_cast<double>(state.width), static_cast<double>(state.height)}};
        return static_cast<bool>(app.renderer().presentSurface(*dl, {18, 24, 38, 255}, dl_opts, false));
    };

    for (int w = 0; w < 3; ++w) {
        if (!presentOnce()) return 1;
    }
    const double ws_start_mib = static_cast<double>(queryWorkingSetBytes()) / (1024.0 * 1024.0);
    const DWORD gdi_start = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    const DWORD user_start = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);

    const auto t_start = Clock::now();
    const auto soak_dur = std::chrono::seconds(soak_sec);
    const auto half_dur = std::chrono::milliseconds(static_cast<long long>(soak_sec) * 500LL);
    double ws_mid_mib = ws_start_mib;
    bool mid_recorded = false;
    std::vector<double> frame_ms;
    frame_ms.reserve(static_cast<std::size_t>(soak_sec) * 35ULL);
    std::uint64_t frames = 0;
    MSG msg{};

    while (Clock::now() - t_start < soak_dur) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        const auto f0 = Clock::now();
        state.angle += 0.05f;
        if ((frames % 15) == 0) {
            (void)app.host().setInputOwner(
                (frames % 30 == 0) ? core::GameInputOwner::gui_overlay : core::GameInputOwner::game_world);
        }
        if (!presentOnce()) {
            (void)app.renderer().detachSurface();
            DestroyWindow(hwnd);
            return 1;
        }
        const auto f1 = Clock::now();
        frame_ms.push_back(std::chrono::duration<double, std::milli>(f1 - f0).count());
        ++frames;
        if (!mid_recorded && (Clock::now() - t_start >= half_dur)) {
            ws_mid_mib = static_cast<double>(queryWorkingSetBytes()) / (1024.0 * 1024.0);
            mid_recorded = true;
        }
        Sleep(20);
    }

    const double ws_end_mib = static_cast<double>(queryWorkingSetBytes()) / (1024.0 * 1024.0);
    SetTimer(hwnd, 1, 10000, nullptr);
    std::uint64_t idle_wakeups = 0;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        ++idle_wakeups;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    const double ws_after_idle_mib = static_cast<double>(queryWorkingSetBytes()) / (1024.0 * 1024.0);
    const DWORD gdi_end = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    const DWORD user_end = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);

    (void)app.renderer().detachSurface();
    DestroyWindow(hwnd);

    std::ranges::sort(frame_ms);
    auto pct = [&](double r) {
        if (frame_ms.empty()) return 0.0;
        const std::size_t idx = std::min(frame_ms.size() - 1, static_cast<std::size_t>(std::ceil(r * frame_ms.size())) - 1);
        return frame_ms[idx];
    };

    std::cout << std::fixed << std::setprecision(3)
              << "SOAK_BENCH PASS app=game_hud backend=" << (use_warp ? "warp" : "hardware")
              << " soak_sec=" << soak_sec
              << " frames=" << frames
              << " frame_p50_ms=" << pct(0.50)
              << " frame_p95_ms=" << pct(0.95)
              << " frame_p99_ms=" << pct(0.99)
              << " frame_max_ms=" << (frame_ms.empty() ? 0.0 : frame_ms.back())
              << " ws_start_mib=" << ws_start_mib
              << " ws_mid_mib=" << ws_mid_mib
              << " ws_end_mib=" << ws_end_mib
              << " ws_after_idle_mib=" << ws_after_idle_mib
              << " ws_drift_mib=" << (ws_after_idle_mib - ws_start_mib)
              << " gdi_start=" << gdi_start << " gdi_end=" << gdi_end
              << " user_start=" << user_start << " user_end=" << user_end
              << " idle_wakeups=" << idle_wakeups << "\n";
    return 0;
}

int runInteractiveWindow(bool use_warp, std::uint32_t bench_idle_ms, bool legacy_poll_loop) {
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    NativeGameHudApp app;
    if (!app.init(use_warp, true)) return 1;
    const auto t_init = Clock::now();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = hudWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"GraphicsUIGameHudWindow";
    RegisterClassExW(&wc);

    // 유휴 벤치마크 최적화 모드에서는 정적 일시정지 상태로 불필요한 3D/HUD 재렌더를 억제한다.
    InteractiveWindowState state{&app, 1280, 720, 0.0f, true, bench_idle_ms == 0 || legacy_poll_loop};
    const DWORD style = (bench_idle_ms > 0) ? WS_OVERLAPPEDWINDOW : (WS_OVERLAPPEDWINDOW | WS_VISIBLE);
    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"GraphicsUI Game Runtime HUD (D3D12 3D Viewport + Safe Area)",
        style,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        1280,
        720,
        nullptr,
        nullptr,
        wc.hInstance,
        &state);
    if (!hwnd) return 1;

    RECT rc{};
    GetClientRect(hwnd, &rc);
    state.width = static_cast<std::uint32_t>(std::max<LONG>(1, rc.right - rc.left));
    state.height = static_cast<std::uint32_t>(std::max<LONG>(1, rc.bottom - rc.top));
    if (!app.renderer().attachSurface(sdk::Win32Surface{hwnd, state.width, state.height})) {
        DestroyWindow(hwnd);
        return 1;
    }
    const auto t_surface = Clock::now();

    auto presentFrame = [&]() -> bool {
        const auto vp_img = app.render3dScene(state.width, state.height, state.angle);
        if (!vp_img) return false;
        core::HudViewportSpec vp{
            static_cast<double>(state.width), static_cast<double>(state.height), 1280.0, 720.0, 24.0, 20.0, 24.0, 20.0};
        std::vector<core::ResolvedHudWidget> layout;
        const auto dl = app.buildHudDisplayList(vp, layout);
        if (!dl) return false;
        sdk::DisplayListOptions dl_opts;
        dl_opts.dpi_scale = 1.0;
        dl_opts.viewport = sdk::ViewportLayer{*vp_img, {0, 0, static_cast<double>(state.width), static_cast<double>(state.height)}};
        return static_cast<bool>(app.renderer().presentSurface(*dl, {18, 24, 38, 255}, dl_opts, false));
    };

    if (!presentFrame()) {
        (void)app.renderer().detachSurface();
        DestroyWindow(hwnd);
        return 1;
    }
    state.dirty = false;
    const auto t_first_present = Clock::now();

    const double idle_cpu_start = queryProcessCpuMs();
    std::uint64_t idle_presents = 0;
    std::uint64_t loop_wakeups = 0;
    if (bench_idle_ms > 0) {
        SetTimer(hwnd, 1, bench_idle_ms, nullptr);
    }

    MSG msg{};
    bool running = true;
    if (legacy_poll_loop) {
        // P18-11 Before 대조군: 기존 PeekMessageW + 무조건 3D 재렌더/present + Sleep(16) 루프.
        while (running) {
            ++loop_wakeups;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    running = false;
                    break;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (!running) break;

            state.angle += 0.02f;
            if (presentFrame()) ++idle_presents;
            Sleep(16);
        }
    } else {
        // P18-11 After 최적화: 정적/일시정지 상태에서는 GetMessageW 커널 대기 + dirty 시에만 present.
        while (running) {
            if (!state.animate_3d) {
                const BOOL gm = GetMessageW(&msg, nullptr, 0, 0);
                if (gm <= 0) break;
                ++loop_wakeups;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                    if (msg.message == WM_QUIT) {
                        running = false;
                        break;
                    }
                    ++loop_wakeups;
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
                if (!running) break;
                if (state.dirty) {
                    if (presentFrame()) ++idle_presents;
                    state.dirty = false;
                }
            } else {
                // 3D 활성 시에는 입력 이벤트를 즉시 깨우는 MsgWaitForMultipleObjects로 16ms 간격 대기.
                (void)MsgWaitForMultipleObjects(0, nullptr, FALSE, 16, QS_ALLINPUT);
                ++loop_wakeups;
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                    if (msg.message == WM_QUIT) {
                        running = false;
                        break;
                    }
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
                if (!running) break;
                if (state.animate_3d) {
                    state.angle += 0.02f;
                    state.dirty = true;
                }
                if (state.dirty) {
                    if (presentFrame()) ++idle_presents;
                    state.dirty = false;
                }
            }
        }
    }

    const auto t_end = Clock::now();
    const double idle_cpu_ms = std::max(0.0, queryProcessCpuMs() - idle_cpu_start);
    const std::uint64_t working_set_bytes = queryWorkingSetBytes();

    (void)app.renderer().detachSurface();
    DestroyWindow(hwnd);

    if (bench_idle_ms > 0) {
        const auto ms = [](Clock::time_point a, Clock::time_point b) {
            return std::chrono::duration<double, std::milli>(b - a).count();
        };
        std::cout << std::fixed << std::setprecision(3)
                  << "STARTUP_IDLE_BENCH PASS app=game_hud mode=" << (legacy_poll_loop ? "legacy_poll" : "event_driven")
                  << " backend=" << (use_warp ? "warp" : "hardware")
                  << " app_init_ms=" << ms(t0, t_init)
                  << " window_surface_ms=" << ms(t_init, t_surface)
                  << " first_present_ms=" << ms(t_surface, t_first_present)
                  << " startup_total_ms=" << ms(t0, t_first_present)
                  << " idle_wall_ms=" << ms(t_first_present, t_end)
                  << " idle_cpu_ms=" << idle_cpu_ms
                  << " idle_presents=" << idle_presents
                  << " loop_wakeups=" << loop_wakeups
                  << " working_set_bytes=" << working_set_bytes << "\n";
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    bool verify = false;
    bool use_warp = false;
    bool legacy_poll_loop = false;
    std::uint32_t bench_idle_ms = 0;
    std::uint32_t soak_sec = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--verify") verify = true;
        else if (arg == "--warp") use_warp = true;
        else if (arg == "--legacy-poll-loop") legacy_poll_loop = true;
        else if (arg == "--bench-idle-ms" && i + 1 < argc) {
            bench_idle_ms = static_cast<std::uint32_t>(std::stoul(argv[++i]));
        } else if (arg == "--soak-sec" && i + 1 < argc) {
            soak_sec = static_cast<std::uint32_t>(std::stoul(argv[++i]));
        }
    }
    if (verify) return runOffscreenVerification(use_warp);
    if (soak_sec > 0) return runLongRunSoak(use_warp, soak_sec);
    return runInteractiveWindow(use_warp, bench_idle_ms, legacy_poll_loop);
}
