// 외부 일반 게임 프로젝트 관점의 경량 GraphicsUI::Core GameRuntime 소비자 검증.
// IDE·Designer·Sandbox 전용 헤더/심볼 의존성 없이 Data IR + GameRuntimeHost + World-Space + Gamepad 계약을 검증한다.

#include <graphics-ui/core/document.hpp>
#include <graphics-ui/core/document_ir.hpp>
#include <graphics-ui/core/game_runtime.hpp>
#include <graphics-ui/core/render.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <span>
#include <string>
#include <vector>

using namespace graphics_ui::core;

static_assert(version.major == 1 && version.minor == 0 && version.patch == 0);

namespace {

bool verifyDataIrMount(const char* ir_path, std::size_t& out_ir_draws) {
    if (!ir_path || ir_path[0] == '\0') {
        Document fallback;
        auto& root = fallback.nodes.emplace_back();
        root.id = "root";
        root.type = DocumentKind::window;
        auto& label = fallback.nodes.emplace_back();
        label.id = "hud-health";
        label.parent = 0;
        label.type = DocumentKind::text_block;
        label.text = "HP 100 / 100";
        auto session = DocumentSession::create(std::move(fallback));
        MockRenderer mock;
        if (!session || !(*session)->render() || !mock.replay((*session)->display())) return false;
        out_ir_draws = mock.recording()->draws().size();
        return out_ir_draws >= 1;
    }

    std::ifstream input(ir_path, std::ios::binary | std::ios::ate);
    if (!input) return false;
    const auto size = input.tellg();
    if (size <= 0 || static_cast<std::uint64_t>(size) > document_ir_byte_limit) return false;
    std::string bytes(static_cast<std::size_t>(size), '\0');
    input.seekg(0);
    if (!input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) return false;

    auto loaded = loadDocumentIr(std::as_bytes(std::span(bytes)));
    if (!loaded || loaded->document.nodes.empty() || loaded->document.nodes.front().id != "root") return false;

    auto session = DocumentSession::create(std::move(loaded->document));
    MockRenderer mock;
    if (!session || !(*session)->render() || !mock.replay((*session)->display())) return false;
    out_ir_draws = mock.recording()->draws().size();
    return out_ir_draws >= 2;
}

} // namespace

int main(int argc, char** argv) {
    // 1. 경량 Data IR (.guir) 마운트 및 헤드리스 렌더링 검증 (IDE 의존성 0)
    std::size_t ir_draws = 0;
    const char* ir_path = (argc >= 2) ? argv[1] : nullptr;
    if (!verifyDataIrMount(ir_path, ir_draws)) {
        std::cerr << "FAIL: Data IR mount/render verification failed\n";
        return 1;
    }

    // 2. GameRuntimeHost 생성: Data-Only 화이트리스트 및 엄격한 예산 상한 설정
    GameRuntimeCapabilities caps;
    caps.allowed_tags = {"Panel", "TextBlock", "ProgressBar", "Button", "Image"};
    caps.allowed_assets = {"tex_crosshair", "tex_minimap"};
    caps.allowed_events = {"hud.resume", "hud.open_inventory", "hud.damage_flash"};

    GameUiBudget budget;
    budget.max_nodes = 8;
    budget.max_texture_bytes = 2u * 1024u * 1024u; // 2 MiB
    budget.max_event_queue = 4;
    budget.max_events_per_frame = 2;
    budget.max_cpu_budget_us = 1500.0;

    auto host_res = GameRuntimeHost::create(caps, budget);
    if (!host_res) {
        std::cerr << "FAIL: GameRuntimeHost::create failed\n";
        return 2;
    }
    auto& host = **host_res;

    // 3. 정상 범용 게임 HUD 마운트
    HudDocumentSpec valid_doc;
    valid_doc.widgets = {
        HudWidgetSpec{"hp-bar", "ProgressBar", "HP 100/100", std::nullopt, 0, HudAnchor::top_left, 0, 0, 220, 28, false, false, 1.0},
        HudWidgetSpec{"minimap", "Image", "Minimap", "tex_minimap", 512u * 1024u, HudAnchor::top_right, 0, 0, 140, 140, false, false, 1.0},
        HudWidgetSpec{"btn-resume", "Button", "Resume", std::nullopt, 0, HudAnchor::bottom_center, 0, -48, 180, 36, true, true, 1.0},
        HudWidgetSpec{"btn-inv", "Button", "Inventory", std::nullopt, 0, HudAnchor::bottom_center, 0, 0, 180, 36, true, true, 1.0},
    };
    const auto rev1 = host.mountDocument(valid_doc);
    if (!rev1 || *rev1 != 1 || host.nodeCount() != 4 || host.usedTextureBytes() != 512u * 1024u) {
        std::cerr << "FAIL: initial HUD mount failed\n";
        return 3;
    }

    // 4. Data-Only 권한 위반(네이티브 코드/파일/네트워크/미허용 태그·에셋) 명시 거부 및 기존 상태 보존
    {
        HudDocumentSpec bad_native = valid_doc;
        bad_native.requests_native_code = true;
        if (host.mountDocument(bad_native).has_value()) return 4;

        HudDocumentSpec bad_fs = valid_doc;
        bad_fs.requests_filesystem = true;
        if (host.mountDocument(bad_fs).has_value()) return 4;

        HudDocumentSpec bad_net = valid_doc;
        bad_net.requests_network = true;
        if (host.mountDocument(bad_net).has_value()) return 4;

        HudDocumentSpec bad_asset = valid_doc;
        bad_asset.widgets.push_back(HudWidgetSpec{"hack", "Image", "X", "unauthorized_tex", 1024, HudAnchor::center});
        if (host.mountDocument(bad_asset).has_value()) return 4;

        if (host.mountRevision() != 1 || host.nodeCount() != 4) return 4;
    }

    // 5. 자원 예산 초과(노드 수 / 텍스처 바이트) 거부 및 롤백 검증
    {
        HudDocumentSpec over_tex = valid_doc;
        over_tex.widgets[1].texture_bytes = 4u * 1024u * 1024u; // 4 MiB > 2 MiB budget
        if (host.mountDocument(over_tex).has_value()) return 5;

        HudDocumentSpec over_nodes = valid_doc;
        for (int i = 0; i < 6; ++i) {
            over_nodes.widgets.push_back(HudWidgetSpec{"extra-" + std::to_string(i), "TextBlock", "N"});
        }
        if (host.mountDocument(over_nodes).has_value()) return 5;

        if (host.mountRevision() != 1 || host.usedTextureBytes() != 512u * 1024u) return 5;
    }

    // 6. 다중 종횡비(16:9, 4:3, 21:9) Safe Area 레이아웃 및 no-hidden-capture 검증
    const std::array<HudViewportSpec, 3> viewports{{
        HudViewportSpec{1280.0, 720.0, 1280.0, 720.0, 32.0, 24.0, 32.0, 24.0},
        HudViewportSpec{1024.0, 768.0, 1280.0, 720.0, 24.0, 20.0, 24.0, 20.0},
        HudViewportSpec{2560.0, 1080.0, 1280.0, 720.0, 48.0, 24.0, 48.0, 24.0},
    }};
    for (const auto& vp : viewports) {
        const auto layout = host.resolveLayout(vp);
        if (!layout || layout->size() != 4) return 6;
        // 화면 중앙 빈 공간은 히트되지 않아야 함 (no-hidden-capture)
        if (host.hitTestInteractive(*layout, vp.width * 0.5, vp.height * 0.5).has_value()) return 6;
        // 상단 좌측 HP 바는 safe_left 이상에 위치
        if ((*layout)[0].bounds.x + 1e-6 < vp.safe_left || (*layout)[0].bounds.y + 1e-6 < vp.safe_top) return 6;
    }

    // 7. 이벤트 화이트리스트 및 프레임당/큐 예산 제한 검증
    if (host.enqueueEvent("hud.unauthorized", "{}").has_value()) return 7;
    if (!host.enqueueEvent("hud.resume", "ok") || !host.enqueueEvent("hud.open_inventory", "slot=1") ||
        !host.enqueueEvent("hud.damage_flash", "15") || !host.enqueueEvent("hud.resume", "ok2")) {
        return 7;
    }
    // 5번째 이벤트는 max_event_queue=4 초과로 거부
    if (host.enqueueEvent("hud.resume", "overflow").has_value()) return 7;
    const auto pumped = host.pumpFrameEvents();
    if (!pumped || pumped->size() != 2 || host.pendingEventCount() != 2) return 7;

    // 8. Gamepad 포커스 순환·확인·취소(game_world 소유권 즉시 반환) 검증
    if (host.inputOwner() != GameInputOwner::game_world) return 8;
    if (!host.setInputOwner(GameInputOwner::gui_overlay)) return 8;
    if (host.focusedWidgetId() != std::optional<std::string>{"btn-resume"}) return 8;
    const auto move_down = host.handleGamepadKey(GamepadKey::dpad_down);
    if (!move_down || host.focusedWidgetId() != std::optional<std::string>{"btn-inv"}) return 8;
    const auto confirmed = host.handleGamepadKey(GamepadKey::confirm);
    if (!confirmed || *confirmed != std::optional<std::string>{"btn-inv"}) return 8;
    const auto cancelled = host.handleGamepadKey(GamepadKey::cancel);
    if (!cancelled || host.inputOwner() != GameInputOwner::game_world || host.focusedWidgetId().has_value()) return 8;

    // 9. World-Space 3D UI 투영, 깊이 오클루전, 카메라 후방 컬링 및 최전경 피킹 검증
    const std::array<WorldUiAnchorSpec, 3> anchors{{
        WorldUiAnchorSpec{"enemy-front", "Boss 85%", 0.0, 0.0, 0.25, 140.0, 28.0, true, true},
        WorldUiAnchorSpec{"enemy-occluded", "Hidden Guard", 0.0, 0.0, 0.85, 140.0, 28.0, true, true},
        WorldUiAnchorSpec{"enemy-behind", "Behind Cam", 0.0, 0.0, -0.50, 140.0, 28.0, true, true},
    }};
    WorldCameraMatrix cam;
    cam.viewport_width = 1280.0;
    cam.viewport_height = 720.0;
    const auto world_items = host.projectWorldUi(anchors, cam, [](double, double) -> std::optional<double> {
        return 0.50; // 씬 깊이 0.50: front(0.25)는 가시, occluded(0.85)는 차폐
    });
    if (!world_items || world_items->size() != 3) return 9;

    const ResolvedWorldUiItem* front = nullptr;
    const ResolvedWorldUiItem* occluded = nullptr;
    const ResolvedWorldUiItem* behind = nullptr;
    for (const auto& it : *world_items) {
        if (it.id == "enemy-front") front = &it;
        if (it.id == "enemy-occluded") occluded = &it;
        if (it.id == "enemy-behind") behind = &it;
    }
    if (!front || !occluded || !behind) return 9;
    if (!front->visible || front->occluded) return 9;
    if (!occluded->visible || !occluded->occluded) return 9;
    if (behind->visible) return 9;

    const auto picked = host.hitTestWorldUi(
        *world_items,
        front->screen_bounds.x + front->screen_bounds.width * 0.5,
        front->screen_bounds.y + front->screen_bounds.height * 0.5);
    if (picked != std::optional<std::string>{"enemy-front"}) return 9;

    // 10. P17-11: Data IR(.guir) 직접 GameRuntimeHost::mountDocumentIr + 부정 capability fixtures 5종 검증
    {
        GameRuntimeCapabilities ir_caps;
        ir_caps.allowed_commands = {"hud.resume"};
        GameUiBudget ir_budget;
        ir_budget.max_nodes = 32;
        ir_budget.max_memory_bytes = 256u * 1024u;
        ir_budget.max_cpu_budget_us = 10000.0;
        auto ir_host_res = GameRuntimeHost::create(ir_caps, ir_budget);
        if (!ir_host_res) return 10;
        auto& ir_host = **ir_host_res;

        if (ir_path && ir_path[0] != '\0') {
            std::ifstream f(ir_path, std::ios::binary | std::ios::ate);
            if (!f) return 10;
            std::string raw(static_cast<std::size_t>(f.tellg()), '\0');
            f.seekg(0);
            if (!f.read(raw.data(), static_cast<std::streamsize>(raw.size()))) return 10;
            const auto ir_rev = ir_host.mountDocumentIr(std::as_bytes(std::span(raw)));
            if (!ir_rev || *ir_rev != 1 || ir_host.nodeCount() == 0 || !ir_host.mountedCoreDocument().has_value()) {
                return 10;
            }
        }
        const auto saved_rev = ir_host.mountRevision();
        const auto saved_nodes = ir_host.nodeCount();

        // Fixture 1: 비허용 컨트롤 종류(CodeEditor)
        Document bad_kind;
        bad_kind.nodes.push_back(DocumentNode{"editor", std::nullopt, DocumentKind::code_editor});
        if (ir_host.mountCoreDocument(bad_kind) != std::unexpected(ErrorCode::evaluation_failed)) return 10;

        // Fixture 2: 외부 HTTPS URI
        Document bad_https;
        DocumentNode n_https;
        n_https.id = "lbl";
        n_https.type = DocumentKind::text_block;
        n_https.text = "https://untrusted.example/hud.png";
        bad_https.nodes.push_back(std::move(n_https));
        if (ir_host.mountCoreDocument(bad_https) != std::unexpected(ErrorCode::evaluation_failed)) return 10;

        // Fixture 3: 외부 file:// URI
        Document bad_file;
        DocumentNode n_file;
        n_file.id = "lbl2";
        n_file.type = DocumentKind::text_block;
        n_file.text = "file://C:/Windows/win.ini";
        bad_file.nodes.push_back(std::move(n_file));
        if (ir_host.mountCoreDocument(bad_file) != std::unexpected(ErrorCode::evaluation_failed)) return 10;

        // Fixture 4: 경로 순회(..)
        Document bad_trav;
        DocumentNode n_trav;
        n_trav.id = "lbl3";
        n_trav.type = DocumentKind::text_block;
        n_trav.text = "../secret.cfg";
        bad_trav.nodes.push_back(std::move(n_trav));
        if (ir_host.mountCoreDocument(bad_trav) != std::unexpected(ErrorCode::evaluation_failed)) return 10;

        // Fixture 5: 미등록 커맨드
        Document bad_cmd;
        DocumentNode n_cmd;
        n_cmd.id = "btn";
        n_cmd.type = DocumentKind::button;
        n_cmd.command = "os.spawn_process";
        bad_cmd.nodes.push_back(std::move(n_cmd));
        if (ir_host.mountCoreDocument(bad_cmd) != std::unexpected(ErrorCode::evaluation_failed)) return 10;

        // 5종 부정 픽스처 거부 후 기존 상태 100% 보존 확인
        if (ir_host.mountRevision() != saved_rev || ir_host.nodeCount() != saved_nodes ||
            ir_host.metrics().rejected_capability_count < 5) {
            return 10;
        }
    }

    // 11. P17-12: 메모리/CPU 예산 경계 롤백 및 1,000회 synthetic capacity/latency/cleanup 검증
    double layout_p95_us = 0.0;
    {
        GameUiBudget tight_budget = budget;
        tight_budget.max_memory_bytes = 512u; // 의도적으로 작은 메모리 상한
        auto mem_host = GameRuntimeHost::create(caps, tight_budget);
        if (!mem_host) return 11;
        if ((*mem_host)->mountDocument(valid_doc) != std::unexpected(ErrorCode::limit_exceeded)) return 11;
        if ((*mem_host)->mountRevision() != 0 || (*mem_host)->nodeCount() != 0) return 11;

        if (host.checkCpuBudget(budget.max_cpu_budget_us + 1.0) != std::unexpected(ErrorCode::limit_exceeded)) return 11;
        if (!host.checkCpuBudget(budget.max_cpu_budget_us)) return 11;

        std::vector<double> samples_us;
        samples_us.reserve(1000);
        for (int i = 0; i < 1000; ++i) {
            const auto t0 = std::chrono::steady_clock::now();
            const auto lay = host.resolveLayout(viewports[static_cast<std::size_t>(i % 3)]);
            if (!lay || lay->size() != 4) return 11;
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            samples_us.push_back(us);
        }
        std::sort(samples_us.begin(), samples_us.end());
        layout_p95_us = samples_us[950];
    }

    // 12. P17-13: 6종 해상도/종횡비 + HudResponsiveRule + HudScaleMode 검증
    {
        HudDocumentSpec resp_doc = valid_doc;
        resp_doc.responsive_rules.push_back(HudResponsiveRule{
            "minimap", std::nullopt, 800.0, std::nullopt, std::nullopt, false});
        if (!host.mountDocument(resp_doc)) return 12;

        const std::array<HudViewportSpec, 6> all_vps{{
            HudViewportSpec{1280.0, 720.0, 1280.0, 720.0, 24.0, 20.0, 24.0, 20.0, HudScaleMode::fit_min},
            HudViewportSpec{1920.0, 1080.0, 1280.0, 720.0, 36.0, 24.0, 36.0, 24.0, HudScaleMode::fit_min},
            HudViewportSpec{3840.0, 2160.0, 1280.0, 720.0, 64.0, 48.0, 64.0, 48.0, HudScaleMode::fit_min},
            HudViewportSpec{1024.0, 768.0, 1280.0, 720.0, 24.0, 20.0, 24.0, 20.0, HudScaleMode::fit_width},
            HudViewportSpec{2560.0, 1080.0, 1280.0, 720.0, 48.0, 24.0, 48.0, 24.0, HudScaleMode::fit_height},
            HudViewportSpec{720.0, 1280.0, 1280.0, 720.0, 16.0, 24.0, 16.0, 24.0, HudScaleMode::fit_min},
        }};
        for (std::size_t i = 0; i < all_vps.size(); ++i) {
            const auto lay = host.resolveLayout(all_vps[i]);
            if (!lay) return 12;
            // 720x1280(인덱스 5)에서는 반응형 규칙으로 minimap이 숨겨져 3개만 배치
            const std::size_t expected_count = (i == 5) ? 3u : 4u;
            if (lay->size() != expected_count) return 12;
        }
    }

    // 13. P17-15: 2D Focus Graph(명시적 링크 + 2D 좌표) + Keyboard 독립성 + closeOverlay Stuck Input 0 검증
    {
        HudDocumentSpec grid_doc;
        grid_doc.widgets = {
            HudWidgetSpec{"tl", "Button", "TL", std::nullopt, 0, HudAnchor::top_left, 20, 20, 100, 40, true, true, 1.0,
                          HudFocusLinks{std::nullopt, "bl", std::nullopt, "tr"}},
            HudWidgetSpec{"tr", "Button", "TR", std::nullopt, 0, HudAnchor::top_left, 180, 20, 100, 40, true, true, 1.0},
            HudWidgetSpec{"bl", "Button", "BL", std::nullopt, 0, HudAnchor::top_left, 20, 100, 100, 40, true, true, 1.0},
            HudWidgetSpec{"br", "Button", "BR", std::nullopt, 0, HudAnchor::top_left, 180, 100, 100, 40, true, true, 1.0},
        };
        if (!host.mountDocument(grid_doc)) return 13;
        const auto grid_layout = host.resolveLayout(viewports[0]);
        if (!grid_layout) return 13;

        if (!host.setInputOwner(GameInputOwner::gui_overlay)) return 13;
        if (host.focusedWidgetId() != std::optional<std::string>{"tl"}) return 13;
        // 명시적 link: tl -> tr
        if (!host.handleGamepadKey(GamepadKey::dpad_right, &*grid_layout) ||
            host.focusedWidgetId() != std::optional<std::string>{"tr"}) return 13;
        // 2D 좌표 공간 탐색: tr -> br
        if (!host.handleGamepadKey(GamepadKey::dpad_down, &*grid_layout) ||
            host.focusedWidgetId() != std::optional<std::string>{"br"}) return 13;
        // 키보드 독립 탐색: br -> bl
        if (!host.handleKeyboardNavigation(GamepadKey::dpad_left, &*grid_layout) ||
            host.focusedWidgetId() != std::optional<std::string>{"bl"} ||
            host.lastInputSource() != GameInputSource::mouse_keyboard) return 13;
        // 눌린 게임패드 키 + 포인터 캡처 상태에서 closeOverlay() -> stuck input 0 보장
        if (!host.pressGamepadKey(GamepadKey::dpad_up) || !host.setPointerCapture("bl") || !host.hasStuckInput()) {
            return 13;
        }
        if (!host.closeOverlay() || host.hasStuckInput() || host.inputOwner() != GameInputOwner::game_world ||
            host.pressedGamepadMask() != 0u || host.capturedWidgetId().has_value()) {
            return 13;
        }
    }

    std::cout << "game_runtime_consumer PASS (ir_draws=" << ir_draws
              << ", viewports=6, world_picked=enemy-front, gamepad_owner_restored=true, stuck_input=0"
              << ", layout_p95_us=" << layout_p95_us << ", sandbox_api=0)\n";
    return 0;
}
