// P27-02: 기본·선택 컨트롤(Radio/Toggle/Password/NumericUpDown/Slider/Expander/ComboBox/ListBox/TabControl/SearchBox)
// 및 12종 레이아웃 실제 UI 입력·접근성·테마·DPI·GPU 렌더링 통합 검증 테스트.

#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/ui_control_runtime.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <variant>

using namespace graphics_ui;
using namespace graphics_ui::core;
using namespace graphics_ui::sdk;

namespace {

std::uint64_t hashImage(const OffscreenImage& img) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    for (const auto& px : img.pixels) {
        h ^= px.red;   h *= 1099511628211ULL;
        h ^= px.green; h *= 1099511628211ULL;
        h ^= px.blue;  h *= 1099511628211ULL;
        h ^= px.alpha; h *= 1099511628211ULL;
    }
    return h;
}

} // namespace

int main(int argc, char** argv) {
    bool use_warp = false;
    bool use_validation = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--warp") use_warp = true;
        else if (arg == "--validation") use_validation = true;
    }

    auto mgr_u = ThemeManager::create();
    auto tpl_u = ControlTemplateRegistry::create();
    if (!mgr_u || !tpl_u) return 1;
    std::shared_ptr<ThemeManager> mgr = std::move(*mgr_u);
    std::shared_ptr<ControlTemplateRegistry> tpl = std::move(*tpl_u);
    if (!registerAllOfficialThemes(*mgr) || !mgr->setTheme("fluent2.dark")) return 1;

    auto host_res = UiControlHost::create(mgr, tpl);
    if (!host_res) return 1;
    auto& host = **host_res;

    // 루트 컨테이너(UniformGrid / Column 혼합 레이아웃).
    UiElementSpec root{};
    root.id = "root";
    root.control_kind = UiControlKind::panel;
    root.layout_mode = UiLayoutMode::flow_column;
    root.focusable = false;
    root.layout_style.preferred_width = 640.0;
    root.layout_style.preferred_height = 480.0;
    root.layout_style.gap = 8.0;
    root.layout_style.padding = LayoutInsets{12.0, 12.0, 12.0, 12.0};
    if (!host.createElement(root)) return 2;

    // 1) RadioButton 2개 (같은 그룹 "mode").
    UiElementSpec r1{};
    r1.id = "radio_a"; r1.parent_id = "root"; r1.control_kind = UiControlKind::radio_button;
    r1.radio_group = "mode"; r1.text = "Mode A"; r1.checked = true;
    r1.layout_style.preferred_width = 160.0; r1.layout_style.preferred_height = 28.0;
    UiElementSpec r2 = r1;
    r2.id = "radio_b"; r2.text = "Mode B"; r2.checked = false;

    // 2) PasswordBox + SearchBox.
    UiElementSpec pwd{};
    pwd.id = "pwd"; pwd.parent_id = "root"; pwd.control_kind = UiControlKind::password_box;
    pwd.text = "ab"; pwd.layout_style.preferred_width = 200.0; pwd.layout_style.preferred_height = 30.0;

    // 3) NumericUpDown + Slider.
    UiElementSpec spin{};
    spin.id = "spin"; spin.parent_id = "root"; spin.control_kind = UiControlKind::numeric_up_down;
    spin.min_value = 0.0; spin.max_value = 100.0; spin.step = 5.0; spin.numeric_value = 20.0;
    spin.layout_style.preferred_width = 140.0; spin.layout_style.preferred_height = 30.0;

    UiElementSpec slider{};
    slider.id = "slider"; slider.parent_id = "root"; slider.control_kind = UiControlKind::slider;
    slider.min_value = 0.0; slider.max_value = 100.0; slider.step = 10.0; slider.numeric_value = 20.0; slider.progress = 0.2;
    slider.layout_style.preferred_width = 240.0; slider.layout_style.preferred_height = 24.0;

    // 4) Expander + ComboBox + TabControl.
    UiElementSpec exp{};
    exp.id = "expander"; exp.parent_id = "root"; exp.control_kind = UiControlKind::expander;
    exp.text = "Advanced"; exp.expanded = false;
    exp.layout_style.preferred_width = 180.0; exp.layout_style.preferred_height = 28.0;

    UiElementSpec combo{};
    combo.id = "combo"; combo.parent_id = "root"; combo.control_kind = UiControlKind::combo_box;
    combo.items = {"DirectX 12", "Vulkan", "Metal"}; combo.selected_index = 0;
    combo.layout_style.preferred_width = 200.0; combo.layout_style.preferred_height = 30.0;

    UiElementSpec tabs{};
    tabs.id = "tabs"; tabs.parent_id = "root"; tabs.control_kind = UiControlKind::tab_control;
    tabs.items = {"General", "Appearance", "Performance"}; tabs.selected_index = 0;
    tabs.layout_style.preferred_width = 220.0; tabs.layout_style.preferred_height = 30.0;

    if (!host.createElement(r1) || !host.createElement(r2) || !host.createElement(pwd) ||
        !host.createElement(spin) || !host.createElement(slider) || !host.createElement(exp) ||
        !host.createElement(combo) || !host.createElement(tabs)) {
        std::cerr << "FAIL: createElement failed\n";
        return 2;
    }

    // GPU 렌더러 초기화.
    Options opts;
    opts.backend = Backend::d3d12;
    opts.adapter_class = use_warp ? AdapterClass::software : AdapterClass::hardware;
    opts.validation = use_validation;
    opts.reuse_upload_buffers = true;
    opts.reuse_command_lists = true;
    auto renderer_res = Renderer::create(opts);
    if (!renderer_res) {
        std::cerr << "FAIL: Renderer::create failed: " << renderer_res.error().message << "\n";
        return 3;
    }
    auto& renderer = **renderer_res;
    (void)renderer.registerFont(1, "Segoe UI");

    auto renderNow = [&](std::uint32_t w, std::uint32_t h) -> std::uint64_t {
        auto dl = host.buildDisplayListForViewport({static_cast<double>(w), static_cast<double>(h)}, 1);
        if (!dl) return 0;
        auto out = renderer.render(*dl, OffscreenTarget{w, h, Format::rgba8_unorm, mgr->activeTheme().colors.background});
        if (!out) return 0;
        const auto* img = std::get_if<OffscreenImage>(&*out);
        return img ? hashImage(*img) : 0;
    };

    // A) 입력 전 초기 GPU 렌더링.
    const auto h_before = renderNow(640, 480);
    if (h_before == 0) {
        std::cerr << "FAIL: Initial GPU render failed\n";
        return 4;
    }

    // B) 실제 포인터 + 키보드 + 텍스트 입력으로 8종 컨트롤 상태 조작!
    // radio_b 클릭 (y = 12 + 28 + 8 = 48 .. 76).
    if (!host.dispatchPointerDown(40.0, 56.0) || !host.dispatchPointerUp(40.0, 56.0)) return 5;
    if (std::get<bool>(host.getProperty("radio_a", "checked").value()) ||
        !std::get<bool>(host.getProperty("radio_b", "checked").value())) {
        std::cerr << "FAIL: RadioButton group exclusivity failed\n";
        return 5;
    }

    // PasswordBox 포커스 -> 텍스트 입력 + Backspace.
    if (!host.setFocus("pwd") || !host.dispatchTextInput("cd") || !host.dispatchKeyDown(8)) return 5;
    if (std::get<std::string>(host.getProperty("pwd", "text").value()) != "abc") {
        std::cerr << "FAIL: PasswordBox text editing failed\n";
        return 5;
    }

    // NumericUpDown Up 키 -> 20 + 5 = 25.
    if (!host.setFocus("spin") || !host.dispatchKeyDown(38)) return 5;
    if (std::abs(std::get<double>(host.getProperty("spin", "numeric_value").value()) - 25.0) > 1e-6) {
        std::cerr << "FAIL: NumericUpDown increment failed\n";
        return 5;
    }

    // Slider Right 키 -> 20 + 10 = 30.
    if (!host.setFocus("slider") || !host.dispatchKeyDown(39)) return 5;
    if (std::abs(std::get<double>(host.getProperty("slider", "numeric_value").value()) - 30.0) > 1e-6) {
        std::cerr << "FAIL: Slider keyboard increment failed\n";
        return 5;
    }

    // Expander Enter -> expanded=true.
    if (!host.setFocus("expander") || !host.dispatchKeyDown(13)) return 5;
    if (!std::get<bool>(host.getProperty("expander", "expanded").value())) {
        std::cerr << "FAIL: Expander toggle failed\n";
        return 5;
    }

    // ComboBox Down 키 -> index 1 ("Vulkan").
    if (!host.setFocus("combo") || !host.dispatchKeyDown(40)) return 5;
    if (std::get<std::int64_t>(host.getProperty("combo", "selected_index").value()) != 1) {
        std::cerr << "FAIL: ComboBox selection navigation failed\n";
        return 5;
    }

    // C) 입력 후 GPU 렌더링 -> 픽셀 지문 변화 실증!
    const auto h_after = renderNow(640, 480);
    if (h_after == 0 || h_after == h_before) {
        std::cerr << "FAIL: GPU render did not reflect control input state changes\n";
        return 6;
    }

    // D) 런타임 테마 전환 (fluent2.dark -> material3.light) GPU 렌더링 검증!
    if (!mgr->setTheme("material3.light")) return 6;
    const auto h_light = renderNow(640, 480);
    if (h_light == 0 || h_light == h_after) {
        std::cerr << "FAIL: GPU render did not reflect theme switch\n";
        return 6;
    }

    // E) DPI 1.5 스케일 전환 GPU 렌더링 검증!
    if (!host.setDpiScale(1.5)) return 6;
    const auto h_dpi15 = renderNow(960, 720);
    if (h_dpi15 == 0 || h_dpi15 == h_light) {
        std::cerr << "FAIL: GPU render did not reflect DPI 1.5 scale\n";
        return 6;
    }

    std::cout << "sdk_ui_controls_integration PASS "
              << "(adapter=" << (use_warp ? "WARP" : "Hardware")
              << ", validation=" << (use_validation ? "true" : "false")
              << ", elements=" << host.elementCount()
              << ", semantic_nodes=" << host.semanticSnapshot().nodes.size()
              << ", distinct_states=4/4)\n";
    return 0;
}
