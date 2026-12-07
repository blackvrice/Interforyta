// P29-06 ~ P29-12: 공식 테마 C++ ThemeProfile -> themes/official/<id>/{manifest.json,tokens.gcss,controls.gcss,templates.gxml,LICENSE} 결정론적 내보내기 도구.

#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/theme_resource_loader.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace graphics_ui::core;

namespace {

std::string variantName(ThemeVariant v) {
    switch (v) {
    case ThemeVariant::light: return "light";
    case ThemeVariant::high_contrast_dark: return "high_contrast_dark";
    case ThemeVariant::high_contrast_light: return "high_contrast_light";
    case ThemeVariant::dark:
    default: return "dark";
    }
}

bool writeThemePackage(const std::filesystem::path& out_root, const ThemeProfile& p) {
    namespace fs = std::filesystem;
    const fs::path dir = out_root / p.id;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) return false;

    const std::string tokens = exportThemeProfileToTokensGcss(p);
    const std::string controls = defaultCommonControlsGcss();
    const std::string templates = defaultCommonTemplatesGxml();
    const std::string license = "MIT License\n\nCopyright (c) 2026 GraphicsUI Contributors\n";

    {
        std::ofstream mf(dir / "manifest.json", std::ios::binary);
        mf << "{\n"
           << "  \"id\": \"" << p.id << "\",\n"
           << "  \"version\": \"1.0.0\",\n"
           << "  \"min_graphics_ui_version\": \"1.0.0\",\n"
           << "  \"license\": \"MIT\",\n"
           << "  \"display_name\": \"" << p.display_name << "\",\n"
           << "  \"design_language\": \"" << p.design_language << "\",\n"
           << "  \"variant\": \"" << variantName(p.variant) << "\",\n"
           << "  \"parent_theme_id\": \"\",\n"
           << "  \"resource_files\": [\"tokens.gcss\", \"controls.gcss\", \"templates.gxml\", \"LICENSE\"]\n"
           << "}\n";
    }
    std::ofstream(dir / "tokens.gcss", std::ios::binary) << tokens;
    std::ofstream(dir / "controls.gcss", std::ios::binary) << controls;
    std::ofstream(dir / "templates.gxml", std::ios::binary) << templates;
    std::ofstream(dir / "LICENSE", std::ios::binary) << license;
    return true;
}

std::vector<std::string> groupThemeIds(std::string_view group) {
    if (group == "A") {
        return {
            "graphics.modern.dark", "graphics.modern.light",
            "graphics.classic.light", "graphics.classic.dark",
            "graphics.high_contrast.dark", "graphics.high_contrast.light",
        };
    }
    if (group == "B") {
        return {"material3.light", "material3.dark", "material2.light", "material2.dark"};
    }
    if (group == "C") {
        return {"fluent2.light", "fluent2.dark", "aero.glass", "aero.basic", "metro.light", "metro.dark"};
    }
    if (group == "D") {
        return {"macos.modern.light", "macos.modern.dark", "aqua.classic", "aqua.brushed_metal", "macos.glass.light", "macos.glass.dark"};
    }
    if (group == "E") {
        return {"adwaita.light", "adwaita.dark", "breeze.light", "breeze.dark", "gtk.classic", "qt.fusion"};
    }
    if (group == "F") {
        return {
            "carbon.light", "carbon.dark", "ant_design.light", "ant_design.dark",
            "bootstrap.light", "primer.light", "primer.dark", "shadcn.light", "shadcn.dark",
            "nord.dark", "catppuccin.mocha", "dracula.dark",
        };
    }
    if (group == "G") {
        return {
            "professional.light", "professional.dark", "visual_studio.dark", "jetbrains.dark",
            "game_editor.dark", "industrial.control", "data_analytics.light",
            "accessibility.large_text", "accessibility.reduced_motion", "performance.low_resource",
        };
    }
    return {};
}

} // namespace

int main(int argc, char** argv) {
    std::string group = "A";
    std::string out_dir = "themes/official";
    for (int i = 1; i + 1 < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--group") group = argv[++i];
        else if (a == "--out") out_dir = argv[++i];
    }

    auto mgr_u = ThemeManager::create();
    if (!mgr_u || !registerAllOfficialThemes(**mgr_u)) return 1;
    auto& mgr = **mgr_u;

    std::vector<ThemeProfile> to_export;
    for (const auto& tid : groupThemeIds(group)) {
        auto tp = mgr.getTheme(tid);
        if (!tp) {
            std::cerr << "FAIL: missing theme " << tid << "\n";
            return 2;
        }
        to_export.push_back(*tp);
    }

    // 그룹별 Variant / Dynamic 테마 포함.
    if (group == "A") {
        ThemeProfile min_l = mgr.getTheme("graphics.modern.light").value();
        min_l.id = "graphics.minimal.light";
        min_l.display_name = "Graphics Minimal Light";
        min_l.design_language = "GraphicsMinimal";
        min_l.shape.control_style = ControlShapeStyle::flat;
        min_l.shape.elevation_shadow_radius = 0.0;
        min_l.shape.radius_medium = 4.0;
        to_export.push_back(std::move(min_l));

        ThemeProfile min_d = mgr.getTheme("graphics.modern.dark").value();
        min_d.id = "graphics.minimal.dark";
        min_d.display_name = "Graphics Minimal Dark";
        min_d.design_language = "GraphicsMinimal";
        min_d.shape.control_style = ControlShapeStyle::flat;
        min_d.shape.elevation_shadow_radius = 0.0;
        min_d.shape.radius_medium = 4.0;
        to_export.push_back(std::move(min_d));

        ThemeProfile hc_c = mgr.getTheme("graphics.high_contrast.dark").value();
        hc_c.id = "graphics.high_contrast.custom";
        hc_c.display_name = "High Contrast Custom";
        hc_c.colors.accent = {0, 255, 160, 255};
        hc_c.colors.focus_ring = {0, 255, 160, 255};
        to_export.push_back(std::move(hc_c));
    } else if (group == "B") {
        to_export.push_back(makeMaterial3DynamicTheme(RenderColor{103, 80, 164, 255}, false));
        to_export.push_back(makeMaterial3DynamicTheme(RenderColor{103, 80, 164, 255}, true));
        ThemeProfile m3_c = mgr.getTheme("material3.light").value();
        m3_c.id = "material3.compact";
        m3_c.display_name = "Material 3 Compact";
        m3_c.spacing.control_padding_x = 10.0;
        m3_c.spacing.control_padding_y = 4.0;
        m3_c.spacing.item_gap = 4.0;
        to_export.push_back(std::move(m3_c));
    } else if (group == "C") {
        ThemeProfile f2_c = mgr.getTheme("fluent2.light").value();
        f2_c.id = "fluent2.compact";
        f2_c.display_name = "Fluent 2 Compact";
        f2_c.spacing.control_padding_x = 8.0;
        f2_c.spacing.control_padding_y = 3.0;
        f2_c.spacing.item_gap = 4.0;
        to_export.push_back(std::move(f2_c));
    }

    for (const auto& tp : to_export) {
        if (!writeThemePackage(out_dir, tp)) {
            std::cerr << "FAIL: writeThemePackage failed for " << tp.id << "\n";
            return 3;
        }
    }
    std::cout << "Exported group " << group << ": " << to_export.size() << " official themes to " << out_dir << "\n";
    return 0;
}
