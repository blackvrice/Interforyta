#include <graphics-ui/core/document.hpp>
#include <graphics-ui/core/document_ir.hpp>
#include <graphics-ui/core/game_runtime.hpp>
#include <graphics-ui/core/render.hpp>

#include <array>
#include <fstream>
#include <iostream>
#include <span>
#include <string>

using namespace graphics_ui::core;

int main(int argc, char** argv) {
    std::size_t ir_draws = 0;
    if (argc >= 2 && argv[1][0] != '\0') {
        std::ifstream in(argv[1], std::ios::binary | std::ios::ate);
        const auto sz = in.tellg();
        if (!in || sz <= 0) return 1;
        std::string bytes(static_cast<std::size_t>(sz), '\0');
        in.seekg(0);
        if (!in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) return 1;
        auto loaded = loadDocumentIr(std::as_bytes(std::span(bytes)));
        if (!loaded) return 1;
        auto session = DocumentSession::create(std::move(loaded->document));
        MockRenderer mock;
        if (!session || !(*session)->render() || !mock.replay((*session)->display())) return 1;
        ir_draws = mock.recording()->draws().size();
    }

    GameRuntimeCapabilities caps;
    caps.allowed_events = {"match.resume"};
    auto host_res = GameRuntimeHost::create(caps, GameUiBudget{8, 1024u * 1024u, 4, 2, 1500.0});
    if (!host_res) return 2;
    auto& host = **host_res;

    HudDocumentSpec doc;
    doc.widgets = {
        HudWidgetSpec{"hp", "ProgressBar", "HP", std::nullopt, 0, HudAnchor::top_left, 0, 0, 200, 24, false, false, 0.8},
        HudWidgetSpec{"resume", "Button", "Resume", std::nullopt, 0, HudAnchor::center, 0, 0, 160, 36, true, true, 1.0},
    };
    if (!host.mountDocument(doc)) return 3;

    HudDocumentSpec bad = doc;
    bad.requests_network = true;
    if (host.mountDocument(bad).has_value()) return 4;

    if (!host.setInputOwner(GameInputOwner::gui_overlay)) return 5;
    if (!host.handleGamepadKey(GamepadKey::cancel) || host.inputOwner() != GameInputOwner::game_world) return 5;

    std::cout << "entrypoint_game_runtime PASS (ir_draws=" << ir_draws << ", owner_restored=true)\n";
    return 0;
}
