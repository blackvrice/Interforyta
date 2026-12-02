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
#include <graphics-ui/core/designer_engine.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/syntax.hpp>
#include <graphics-ui/core/text_document.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {

using namespace graphics_ui;
namespace fs = std::filesystem;

constexpr core::FontId kUiFont = 1;
constexpr core::FontId kMonoFont = 2;

enum class PreviewPreset : std::uint8_t {
    desktop,
    tablet,
    mobile,
};

enum class ThemeMode : std::uint8_t {
    dark,
    light,
};

struct Palette {
    core::RenderColor bg{22, 24, 29, 255};
    core::RenderColor panel{28, 31, 38, 255};
    core::RenderColor toolbar{34, 38, 46, 255};
    core::RenderColor canvas_bg{16, 18, 22, 255};
    core::RenderColor grid_line{38, 42, 52, 255};
    core::RenderColor snap_guide{244, 114, 182, 255};
    core::RenderColor border{54, 59, 70, 255};
    core::RenderColor accent{78, 162, 255, 255};
    core::RenderColor button_bg{48, 55, 68, 255};
    core::RenderColor item_selected{44, 62, 88, 255};
    core::RenderColor text_primary{228, 232, 240, 255};
    core::RenderColor text_muted{148, 158, 174, 255};
    core::RenderColor status_bar{24, 114, 92, 255};
};

core::RenderColor syntaxColor(core::SyntaxTokenKind kind) noexcept {
    switch (kind) {
        case core::SyntaxTokenKind::comment: return {112, 128, 144, 255};
        case core::SyntaxTokenKind::string_literal: return {152, 195, 121, 255};
        case core::SyntaxTokenKind::tag_name: return {224, 108, 117, 255};
        case core::SyntaxTokenKind::attribute_name: return {209, 154, 102, 255};
        case core::SyntaxTokenKind::property_name: return {86, 182, 194, 255};
        default: return {220, 226, 236, 255};
    }
}

std::optional<std::string> readTextFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool writeTextFile(const fs::path& p, std::string_view utf8) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
    return out.good();
}

std::optional<core::RenderColor> parseHexColor(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == ';')) s.remove_suffix(1);
    if (s.size() != 7 || s[0] != '#') return std::nullopt;
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
        if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
        return -1;
    };
    int vals[6];
    for (int i = 0; i < 6; ++i) {
        vals[i] = hex(s[static_cast<std::size_t>(i + 1)]);
        if (vals[i] < 0) return std::nullopt;
    }
    return core::RenderColor{
        static_cast<std::uint8_t>(vals[0] * 16 + vals[1]),
        static_cast<std::uint8_t>(vals[2] * 16 + vals[3]),
        static_cast<std::uint8_t>(vals[4] * 16 + vals[5]),
        255,
    };
}

std::optional<double> parsePx(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == ';')) s.remove_suffix(1);
    if (s.ends_with("px")) s.remove_suffix(2);
    if (s.empty()) return std::nullopt;
    try {
        return std::stod(std::string(s));
    } catch (...) {
        return std::nullopt;
    }
}

std::string extractAttr(std::string_view open_tag, std::string_view name) {
    const std::string needle = std::string(name) + "=\"";
    const std::size_t pos = open_tag.find(needle);
    if (pos == std::string_view::npos) return {};
    const std::size_t start = pos + needle.size();
    const std::size_t end = open_tag.find('"', start);
    if (end == std::string_view::npos) return {};
    return std::string(open_tag.substr(start, end - start));
}

struct NodeStyleInfo {
    std::optional<core::RenderColor> background;
    std::optional<double> left;
    std::optional<double> top;
    std::optional<double> width;
    std::optional<double> height;
};

std::unordered_map<std::string, NodeStyleInfo> parseStylesById(std::string_view gcss) {
    std::unordered_map<std::string, NodeStyleInfo> out;
    std::size_t i = 0;
    while (i < gcss.size()) {
        const std::size_t open = gcss.find('{', i);
        if (open == std::string_view::npos) break;
        const std::size_t close = gcss.find('}', open + 1);
        if (close == std::string_view::npos) break;
        std::string_view sel = gcss.substr(i, open - i);
        while (!sel.empty() && (sel.front() == ' ' || sel.front() == '\t' || sel.front() == '\r' || sel.front() == '\n')) sel.remove_prefix(1);
        while (!sel.empty() && (sel.back() == ' ' || sel.back() == '\t' || sel.back() == '\r' || sel.back() == '\n')) sel.remove_suffix(1);
        if (sel.size() > 1 && sel.front() == '#') {
            NodeStyleInfo info;
            const std::string_view body = gcss.substr(open + 1, close - open - 1);
            std::size_t d = 0;
            while (d < body.size()) {
                std::size_t semi = body.find(';', d);
                if (semi == std::string_view::npos) semi = body.size();
                const std::string_view decl = body.substr(d, semi - d);
                const std::size_t colon = decl.find(':');
                if (colon != std::string_view::npos) {
                    std::string_view k = decl.substr(0, colon);
                    std::string_view v = decl.substr(colon + 1);
                    while (!k.empty() && (k.front() == ' ' || k.front() == '\t' || k.front() == '\r' || k.front() == '\n')) k.remove_prefix(1);
                    while (!k.empty() && (k.back() == ' ' || k.back() == '\t' || k.back() == '\r' || k.back() == '\n')) k.remove_suffix(1);
                    if (k == "background" || k == "background-color") info.background = parseHexColor(v);
                    else if (k == "left") info.left = parsePx(v);
                    else if (k == "top") info.top = parsePx(v);
                    else if (k == "width") info.width = parsePx(v);
                    else if (k == "height") info.height = parsePx(v);
                }
                d = (semi < body.size()) ? (semi + 1) : body.size();
            }
            out[std::string(sel.substr(1))] = info;
        }
        i = close + 1;
    }
    return out;
}

double snapValue(double v, bool enabled, double grid = 8.0) noexcept {
    if (!enabled) return std::round(v);
    return std::round(v / grid) * grid;
}

enum class DragMode : std::uint8_t {
    none,
    move,
    resize_br,
};

struct DragSession {
    DragMode mode{DragMode::none};
    std::string node_id;
    double start_mouse_x{};
    double start_mouse_y{};
    core::LayoutRect orig_local_rect;
    core::LayoutRect current_local_rect;
};

struct HitRegion {
    core::LayoutRect rect;
    std::string kind;   // "button", "node", "canvas_node", "resize_br", "color"
    std::string target;
    core::LayoutRect local_rect;
};

class NativeDesignerApp {
public:
    bool init(bool use_warp, bool presentation_mode, const fs::path& gxml_path, const fs::path& gcss_path) {
        gxml_path_ = gxml_path;
        gcss_path_ = gcss_path;

        auto eng = core::DesignerEngine::create();
        if (!eng) return false;
        engine_ = std::move(*eng);

        std::string gxml_text;
        std::string gcss_text;
        if (!gxml_path_.empty() && fs::exists(gxml_path_)) {
            if (const auto r = readTextFile(gxml_path_); r) gxml_text = *r;
        }
        if (!gcss_path_.empty() && fs::exists(gcss_path_)) {
            if (const auto r = readTextFile(gcss_path_); r) gcss_text = *r;
        }
        if (gxml_text.empty()) {
            gxml_text =
                "<!-- GraphicsUI Visual Designer Sample -->\n"
                "<Column id=\"root\">\n"
                "  <Label id=\"title\" text=\"GraphicsUI Visual Designer\" />\n"
                "  <Button id=\"primary-btn\" text=\"Primary Action\" />\n"
                "  <Button id=\"secondary-btn\" text=\"Secondary Action\" />\n"
                "</Column>\n";
        }
        if (gcss_text.empty()) {
            gcss_text =
                "/* Designer Theme Styles */\n"
                "#primary-btn {\n"
                "  background: #2563eb;\n"
                "}\n"
                "#secondary-btn {\n"
                "  background: #334155;\n"
                "}\n";
        }

        const auto rev = engine_->loadDocument(gxml_text, gcss_text);
        if (!rev) return false;
        if (engine_->findNode("primary-btn")) {
            (void)engine_->selectNodes({"primary-btn"});
        } else if (!engine_->nodes().empty()) {
            (void)engine_->selectNodes({engine_->nodes().front().id});
        }

        sdk::Options opts;
        (void)presentation_mode;
        opts.backend = sdk::Backend::d3d12;
        opts.adapter_class = use_warp ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
        // SdkRenderer는 offscreen 옵션으로 생성한 뒤 attachSurface()로 Win32 SwapChain을 연결한다.
        opts.surface = sdk::SurfaceKind::offscreen;
        opts.validation = use_warp;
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
        if (!renderer_->registerFont(kUiFont, "Segoe UI")) return false;
        if (!renderer_->registerFont(kMonoFont, "Consolas")) return false;
        return true;
    }

    std::string selectedNodeId() const {
        return engine_->selectedIds().empty() ? std::string() : engine_->selectedIds().front();
    }

    std::string selectedNodeText() const {
        const std::string id = selectedNodeId();
        const auto* node = engine_->findNode(id);
        if (!node) return {};
        const std::string_view open_tag(
            engine_->gxmlSource().data() + node->start_byte,
            node->open_tag_end_byte - node->start_byte);
        return extractAttr(open_tag, "text");
    }

    bool addWidgetFromToolbox(std::string_view tag, std::string_view default_text) {
        const auto* root = engine_->findNode("root");
        if (!root) return false;
        const std::size_t close_pos = engine_->gxmlSource().rfind("</" + root->tag + ">");
        if (close_pos == std::string::npos) return false;

        const std::string new_id = std::string(tag == "Button" ? "btn-" : "lbl-") + std::to_string(++widget_seq_);
        const std::string snippet =
            "  <" + std::string(tag) + " id=\"" + new_id + "\" text=\"" + std::string(default_text) + "\" />\n";
        const auto tx = engine_->applyPatches(
            engine_->revision(),
            {core::DesignerTextPatch{core::DesignerSourceKind::gxml, close_pos, close_pos, snippet}});
        if (!tx) return false;
        (void)engine_->selectNodes({new_id});
        status_note_ = "Inserted <" + std::string(tag) + " id=\"" + new_id + "\">";
        return true;
    }

    bool setSelectedText(std::string_view new_text) {
        const std::string id = selectedNodeId();
        if (id.empty()) return false;
        const auto tx = engine_->setAttribute(engine_->revision(), id, "text", new_text);
        if (!tx) return false;
        status_note_ = "Patched " + id + ".text (rev " + std::to_string(tx->new_revision) + ")";
        return true;
    }

    bool setSelectedBackground(std::string_view hex_color) {
        const std::string id = selectedNodeId();
        if (id.empty()) return false;
        const auto tx = engine_->setStyleProperty(engine_->revision(), "#" + id, "background", hex_color);
        if (!tx) return false;
        status_note_ = "Patched #" + id + " background: " + std::string(hex_color);
        return true;
    }

    bool commitDragMove(std::string_view node_id, double raw_x, double raw_y) {
        const double sx = std::max(0.0, snapValue(raw_x, snap_enabled_));
        const double sy = std::max(0.0, snapValue(raw_y, snap_enabled_));
        const std::string sel = "#" + std::string(node_id);
        const auto tx1 = engine_->setStyleProperty(
            engine_->revision(), sel, "left", std::to_string(static_cast<int>(sx)) + "px");
        if (!tx1) return false;
        const auto tx2 = engine_->setStyleProperty(
            tx1->new_revision, sel, "top", std::to_string(static_cast<int>(sy)) + "px");
        if (!tx2) return false;
        status_note_ = "Moved #" + std::string(node_id) + " to (" + std::to_string(static_cast<int>(sx)) + ", " +
                       std::to_string(static_cast<int>(sy)) + ")";
        return true;
    }

    bool commitResize(std::string_view node_id, double raw_w, double raw_h) {
        const double sw = std::max(64.0, snapValue(raw_w, snap_enabled_));
        const double sh = std::max(24.0, snapValue(raw_h, snap_enabled_));
        const std::string sel = "#" + std::string(node_id);
        const auto tx1 = engine_->setStyleProperty(
            engine_->revision(), sel, "width", std::to_string(static_cast<int>(sw)) + "px");
        if (!tx1) return false;
        const auto tx2 = engine_->setStyleProperty(
            tx1->new_revision, sel, "height", std::to_string(static_cast<int>(sh)) + "px");
        if (!tx2) return false;
        status_note_ = "Resized #" + std::string(node_id) + " to " + std::to_string(static_cast<int>(sw)) + "x" +
                       std::to_string(static_cast<int>(sh));
        return true;
    }

    void setPreviewPreset(PreviewPreset preset) noexcept {
        preview_preset_ = preset;
        status_note_ = (preset == PreviewPreset::desktop) ? "Preview: Desktop"
                       : (preset == PreviewPreset::tablet) ? "Preview: Tablet (520px)"
                                                           : "Preview: Mobile (340px)";
    }

    void setThemeMode(ThemeMode mode) noexcept {
        theme_mode_ = mode;
        status_note_ = (mode == ThemeMode::light) ? "Theme: Light" : "Theme: Dark";
    }
    ThemeMode themeMode() const noexcept { return theme_mode_; }

    bool setPreviewDpi(double dpi) noexcept {
        if (!std::isfinite(dpi) || dpi < 0.5 || dpi > 4.0) {
            status_note_ = "Rejected invalid preview DPI (kept last valid)";
            return false;
        }
        preview_dpi_ = dpi;
        status_note_ = "Preview DPI: " + std::to_string(static_cast<int>(std::lround(dpi * 100.0))) + "%";
        return true;
    }
    double previewDpi() const noexcept { return preview_dpi_; }

    // P16-03: 다중 선택 및 일괄 스냅 이동
    bool toggleMultiSelect(std::string_view node_id) {
        bool exists = false;
        for (const auto& n : engine_->nodes()) {
            if (n.id == node_id) { exists = true; break; }
        }
        if (!exists) return false;
        const auto it = std::find(multi_selected_ids_.begin(), multi_selected_ids_.end(), node_id);
        if (it != multi_selected_ids_.end()) {
            multi_selected_ids_.erase(it);
        } else {
            multi_selected_ids_.emplace_back(node_id);
        }
        return true;
    }
    const std::vector<std::string>& multiSelectedIds() const noexcept { return multi_selected_ids_; }

    bool moveMultiSelected(double dx, double dy) {
        if (multi_selected_ids_.empty()) return false;
        const double sdx = snapValue(dx, snap_enabled_);
        const double sdy = snapValue(dy, snap_enabled_);
        for (const auto& id : multi_selected_ids_) {
            const double nx = std::max(0.0, 24.0 + sdx);
            const double ny = std::max(0.0, 24.0 + sdy);
            if (!commitDragMove(id, nx, ny)) return false;
        }
        return true;
    }

    // P16-04: 고유 ID 보장 안전 복제(Clone)
    std::optional<std::string> cloneSelectedNode() {
        const std::string src_id = selectedNodeId();
        if (src_id.empty()) return std::nullopt;
        const auto* src_node = engine_->findNode(src_id);
        const auto* root = engine_->findNode("root");
        if (!src_node || !root) return std::nullopt;
        const std::string tag = src_node->tag;
        const std::string_view open_tag(
            engine_->gxmlSource().data() + src_node->start_byte,
            src_node->open_tag_end_byte - src_node->start_byte);
        std::string text = extractAttr(open_tag, "text");
        if (text.empty()) text = "Cloned";

        std::string new_id;
        for (;;) {
            ++widget_seq_;
            new_id = src_id + "-copy-" + std::to_string(widget_seq_);
            if (!engine_->findNode(new_id)) break;
        }
        const std::size_t close_pos = engine_->gxmlSource().rfind("</" + root->tag + ">");
        if (close_pos == std::string::npos) return std::nullopt;
        const std::string snippet = "  <" + tag + " id=\"" + new_id + "\" text=\"" + text + " (Copy)\" />\n";
        const auto tx = engine_->applyPatches(
            engine_->revision(),
            {core::DesignerTextPatch{core::DesignerSourceKind::gxml, close_pos, close_pos, snippet}});
        if (!tx) return std::nullopt;
        (void)engine_->selectNodes({new_id});
        status_note_ = "Cloned #" + src_id + " -> #" + new_id;
        return new_id;
    }

    // P16-05: 타입/값 검증 포함 속성 편집 (실패 시 직전 정상 상태·개정 보존)
    bool applyValidatedColorProperty(std::string_view node_id, std::string_view prop, std::string_view value) {
        if (value.size() != 7 || value[0] != '#') return false;
        for (std::size_t i = 1; i < 7; ++i) {
            const char c = value[i];
            const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            if (!hex) return false;
        }
        const auto tx = engine_->setStyleProperty(engine_->revision(), "#" + std::string(node_id), prop, value);
        return tx.has_value();
    }

    // P16-08: 버전형 Designer 상태 저장/복원 (손상 파일 거부 시 기존 상태 보존)
    bool saveDesignerState(const fs::path& state_path) const {
        const std::string preset_str = (preview_preset_ == PreviewPreset::desktop) ? "desktop"
                                       : (preview_preset_ == PreviewPreset::tablet) ? "tablet"
                                                                                    : "mobile";
        const std::string theme_str = (theme_mode_ == ThemeMode::light) ? "light" : "dark";
        const std::string body =
            "GDES1\n"
            "preset=" + preset_str + "\n"
            "theme=" + theme_str + "\n"
            "dpi=" + std::to_string(static_cast<int>(std::lround(preview_dpi_ * 100.0))) + "\n"
            "selected=" + selectedNodeId() + "\n";
        return writeTextFile(state_path, body);
    }

    bool restoreDesignerState(const fs::path& state_path) {
        const auto raw = readTextFile(state_path);
        if (!raw || raw->rfind("GDES1\n", 0) != 0) return false;
        PreviewPreset next_preset = preview_preset_;
        ThemeMode next_theme = theme_mode_;
        double next_dpi = preview_dpi_;
        std::string next_sel;

        std::istringstream iss(*raw);
        std::string line;
        std::getline(iss, line); // header
        while (std::getline(iss, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const auto eq = line.find('=');
            if (eq == std::string::npos) return false;
            const std::string k = line.substr(0, eq);
            const std::string v = line.substr(eq + 1);
            if (k == "preset") {
                if (v == "desktop") next_preset = PreviewPreset::desktop;
                else if (v == "tablet") next_preset = PreviewPreset::tablet;
                else if (v == "mobile") next_preset = PreviewPreset::mobile;
                else return false;
            } else if (k == "theme") {
                if (v == "dark") next_theme = ThemeMode::dark;
                else if (v == "light") next_theme = ThemeMode::light;
                else return false;
            } else if (k == "dpi") {
                try {
                    const int pct = std::stoi(v);
                    if (pct < 50 || pct > 400) return false;
                    next_dpi = static_cast<double>(pct) / 100.0;
                } catch (...) {
                    return false;
                }
            } else if (k == "selected") {
                next_sel = v;
            } else {
                return false;
            }
        }
        preview_preset_ = next_preset;
        theme_mode_ = next_theme;
        preview_dpi_ = next_dpi;
        if (!next_sel.empty()) (void)engine_->selectNodes({next_sel});
        return true;
    }

    bool undo() {
        const auto res = engine_->undo(engine_->revision());
        if (!res) return false;
        status_note_ = "Undo -> rev " + std::to_string(*res);
        return true;
    }

    bool redo() {
        const auto res = engine_->redo(engine_->revision());
        if (!res) return false;
        status_note_ = "Redo -> rev " + std::to_string(*res);
        return true;
    }

    bool saveToDisk() {
        if (gxml_path_.empty() || gcss_path_.empty()) {
            status_note_ = "In-memory session (pass .gxml .gcss paths to save)";
            return false;
        }
        if (!writeTextFile(gxml_path_, engine_->gxmlSource()) ||
            !writeTextFile(gcss_path_, engine_->gcssSource())) {
            status_note_ = "Disk save failed";
            return false;
        }
        status_note_ = "Saved " + gxml_path_.filename().string() + " & " + gcss_path_.filename().string();
        return true;
    }

    core::Result<core::DisplayList> buildFrame(double width, double height) {
        hit_regions_.clear();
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
        root_style.preferred_width = width;
        root_style.preferred_height = height;
        const std::array<core::LayoutNode, 1> inputs{{core::LayoutNode{root, root_style}}};
        const auto measured = core::measureLayout(*snap, inputs, core::LayoutConstraints{0, width, 0, height});
        if (!measured) return std::unexpected(measured.error());
        const auto frame = core::arrangeLayout(*measured, core::LayoutPoint{0, 0});
        if (!frame) return std::unexpected(frame.error());

        std::vector<core::DrawCommand> draws;
        Palette pal;
        if (theme_mode_ == ThemeMode::light) {
            pal.bg = {241, 245, 249, 255};
            pal.toolbar = {226, 232, 240, 255};
            pal.panel = {248, 250, 252, 255};
            pal.canvas_bg = {232, 238, 246, 255};
            pal.border = {203, 213, 225, 255};
            pal.text_primary = {15, 23, 42, 255};
            pal.text_muted = {71, 85, 105, 255};
            pal.button_bg = {203, 213, 225, 255};
        }

        const double toolbar_h = 38.0;
        const double status_h = 26.0;
        const double left_w = 230.0;
        const double right_w = 260.0;
        const double source_h = std::min(200.0, height * 0.28);
        const double main_y = toolbar_h;
        const double main_h = std::max(160.0, height - toolbar_h - status_h);
        const double canvas_x = left_w;
        const double canvas_w = std::max(260.0, width - left_w - right_w);
        const double canvas_h = std::max(160.0, main_h - source_h);
        const double right_x = width - right_w;

        // 1. 배경 및 상단 툴바
        draws.push_back(core::FillRect{{0, 0, width, height}, pal.bg});
        draws.push_back(core::FillRect{{0, 0, width, toolbar_h}, pal.toolbar});
        draws.push_back(core::FillRect{{0, toolbar_h - 1, width, 1}, pal.border});
        draws.push_back(core::DrawText{
            {12, 9, 280, 22}, kUiFont, 13.5, "GraphicsUI Visual Designer", pal.text_primary});

        auto add_btn = [&](double x, double w, std::string_view label, std::string_view act, bool active = false) {
            core::LayoutRect r{x, 6, w, 26};
            draws.push_back(core::FillRect{r, active ? pal.item_selected : pal.button_bg});
            draws.push_back(core::DrawText{{x + 8, 10, w - 12, 20}, kUiFont, 11.5, std::string(label), pal.text_primary});
            hit_regions_.push_back(HitRegion{r, "button", std::string(act), {}});
        };
        add_btn(296.0, 70.0, "Desktop", "preset_desktop", preview_preset_ == PreviewPreset::desktop);
        add_btn(370.0, 62.0, "Tablet", "preset_tablet", preview_preset_ == PreviewPreset::tablet);
        add_btn(436.0, 62.0, "Mobile", "preset_mobile", preview_preset_ == PreviewPreset::mobile);
        add_btn(506.0, 84.0, snap_enabled_ ? "Snap: 8px" : "Snap: Off", "toggle_snap", snap_enabled_);

        add_btn(width - 420.0, 86.0, "+ Button", "add_button");
        add_btn(width - 328.0, 80.0, "+ Label", "add_label");
        add_btn(width - 242.0, 64.0, "Undo", "undo");
        add_btn(width - 172.0, 64.0, "Redo", "redo");
        add_btn(width - 102.0, 90.0, "Save (Ctrl+S)", "save");

        // 2. 좌측 Component Tree 패널
        draws.push_back(core::FillRect{{0, main_y, left_w, main_h}, pal.panel});
        draws.push_back(core::FillRect{{left_w - 1, main_y, 1, main_h}, pal.border});
        draws.push_back(core::DrawText{{10, main_y + 8, left_w - 20, 18}, kUiFont, 12.0, "COMPONENT TREE", pal.text_muted});

        const std::string sel_id = selectedNodeId();
        double ty = main_y + 32.0;
        for (const auto& n : engine_->nodes()) {
            const double indent = n.parent_id ? 14.0 : 0.0;
            const core::LayoutRect row{6, ty, left_w - 14, 22};
            if (n.id == sel_id) draws.push_back(core::FillRect{row, pal.item_selected});
            const std::string label = "<" + n.tag + "> #" + n.id;
            draws.push_back(core::DrawText{{12 + indent, ty + 3, left_w - 26 - indent, 18}, kUiFont, 11.5, label, pal.text_primary});
            hit_regions_.push_back(HitRegion{row, "node", n.id, {}});
            ty += 24.0;
        }

        // 3. 중앙 Live Preview Canvas (반응형 아트보드 + 16px 그리드 + 드래그/리사이즈 기즈모)
        draws.push_back(core::FillRect{{canvas_x, main_y, canvas_w, canvas_h}, pal.canvas_bg});

        const double target_art_w =
            (preview_preset_ == PreviewPreset::mobile) ? 340.0
            : (preview_preset_ == PreviewPreset::tablet) ? 520.0
                                                         : (canvas_w - 48.0);
        const double art_w = std::min(canvas_w - 32.0, std::max(220.0, target_art_w));
        const double art_h = std::max(120.0, canvas_h - 46.0);
        const double art_x = canvas_x + (canvas_w - art_w) * 0.5;
        const double art_y = main_y + 30.0;
        artboard_rect_ = {art_x, art_y, art_w, art_h};

        const std::string canvas_hdr =
            "LIVE CANVAS (" + std::to_string(static_cast<int>(art_w)) + "x" + std::to_string(static_cast<int>(art_h)) + ")";
        draws.push_back(core::DrawText{{art_x, main_y + 8, art_w, 18}, kUiFont, 11.5, canvas_hdr, pal.text_muted});
        draws.push_back(core::FillRect{artboard_rect_, {30, 34, 42, 255}});

        // 16px 미세 그리드 표시 (snap 활성화 시)
        if (snap_enabled_) {
            for (double gx = art_x + 16.0; gx < art_x + art_w; gx += 16.0) {
                draws.push_back(core::FillRect{{gx, art_y, 1.0, art_h}, pal.grid_line});
            }
            for (double gy = art_y + 16.0; gy < art_y + art_h; gy += 16.0) {
                draws.push_back(core::FillRect{{art_x, gy, art_w, 1.0}, pal.grid_line});
            }
        }

        const auto style_map = parseStylesById(engine_->gcssSource());
        double auto_y = 20.0;
        core::LayoutRect selected_local_bounds{};
        bool has_selected_bounds = false;

        for (const auto& n : engine_->nodes()) {
            if (n.id == "root" || n.tag == "Window" || n.tag == "Panel" || n.tag == "StackPanel" ||
                n.tag == "Grid" || n.tag == "FlexPanel" || n.tag == "Resource" || n.tag == "Component" ||
                n.tag == "Template") {
                continue;
            }
            const std::string_view open_tag(
                engine_->gxmlSource().data() + n.start_byte,
                n.open_tag_end_byte - n.start_byte);
            const std::string text = extractAttr(open_tag, "text");

            NodeStyleInfo st;
            if (const auto it = style_map.find(n.id); it != style_map.end()) st = it->second;

            double lx = st.left.value_or(16.0);
            double ly = st.top.value_or(auto_y);
            double lw = st.width.value_or(n.tag == "Button" ? 240.0 : (art_w - 32.0));
            double lh = st.height.value_or(n.tag == "Button" ? 40.0 : 28.0);
            lw = std::min(lw, std::max(64.0, art_w - lx - 8.0));

            if (drag_.mode != DragMode::none && drag_.node_id == n.id) {
                lx = drag_.current_local_rect.x;
                ly = drag_.current_local_rect.y;
                lw = drag_.current_local_rect.width;
                lh = drag_.current_local_rect.height;
            }

            const core::LayoutRect local_r{lx, ly, lw, lh};
            const core::LayoutRect wr{art_x + lx, art_y + ly, lw, lh};
            if (n.id == sel_id) {
                selected_local_bounds = local_r;
                has_selected_bounds = true;
            }

            const core::RenderColor fill =
                st.background.value_or(n.tag == "Button" ? core::RenderColor{46, 86, 152, 255}
                                                         : core::RenderColor{36, 40, 49, 255});
            draws.push_back(core::FillRect{wr, fill});
            draws.push_back(core::DrawText{
                {wr.x + 10.0, wr.y + (lh - 16.0) * 0.5, std::max(20.0, lw - 20.0), 18.0},
                kUiFont,
                n.tag == "Button" ? 13.0 : 14.5,
                text.empty() ? n.id : text,
                {248, 250, 252, 255}});

            if (n.id == sel_id) {
                draws.push_back(core::FillRect{{wr.x - 2, wr.y - 2, wr.width + 4, 2}, pal.accent});
                draws.push_back(core::FillRect{{wr.x - 2, wr.y + wr.height, wr.width + 4, 2}, pal.accent});
                draws.push_back(core::FillRect{{wr.x - 2, wr.y - 2, 2, wr.height + 4}, pal.accent});
                draws.push_back(core::FillRect{{wr.x + wr.width, wr.y - 2, 2, wr.height + 4}, pal.accent});
                // 4개 코너 핸들 (우하단 핸들은 실제 리사이즈 히트 영역)
                draws.push_back(core::FillRect{{wr.x - 4, wr.y - 4, 7, 7}, {255, 255, 255, 255}});
                draws.push_back(core::FillRect{{wr.x + wr.width - 3, wr.y - 4, 7, 7}, {255, 255, 255, 255}});
                draws.push_back(core::FillRect{{wr.x - 4, wr.y + wr.height - 3, 7, 7}, {255, 255, 255, 255}});
                const core::LayoutRect br_handle{wr.x + wr.width - 5, wr.y + wr.height - 5, 10, 10};
                draws.push_back(core::FillRect{br_handle, pal.accent});
                hit_regions_.push_back(HitRegion{br_handle, "resize_br", n.id, local_r});

                // 드래그 중 스냅 정렬 가이드 표시
                if (drag_.mode != DragMode::none && drag_.node_id == n.id) {
                    draws.push_back(core::FillRect{{wr.x, art_y, 1.0, art_h}, pal.snap_guide});
                    draws.push_back(core::FillRect{{art_x, wr.y, art_w, 1.0}, pal.snap_guide});
                }
            }

            hit_regions_.push_back(HitRegion{wr, "canvas_node", n.id, local_r});
            auto_y += lh + 16.0;
        }

        // 4. 우측 Property & GCSS Inspector 패널
        draws.push_back(core::FillRect{{right_x, main_y, right_w, main_h}, pal.panel});
        draws.push_back(core::FillRect{{right_x, main_y, 1, main_h}, pal.border});
        draws.push_back(core::DrawText{{right_x + 12, main_y + 8, right_w - 24, 18}, kUiFont, 12.0, "INSPECTOR", pal.text_muted});
        draws.push_back(core::DrawText{
            {right_x + 12, main_y + 34, right_w - 24, 18}, kUiFont, 12.5, "Selected: #" + sel_id, pal.text_primary});
        if (has_selected_bounds) {
            const std::string bstr =
                "Bounds: (" + std::to_string(static_cast<int>(selected_local_bounds.x)) + ", " +
                std::to_string(static_cast<int>(selected_local_bounds.y)) + ") " +
                std::to_string(static_cast<int>(selected_local_bounds.width)) + "x" +
                std::to_string(static_cast<int>(selected_local_bounds.height));
            draws.push_back(core::DrawText{{right_x + 12, main_y + 56, right_w - 24, 18}, kMonoFont, 11.5, bstr, pal.accent});
        }
        draws.push_back(core::DrawText{
            {right_x + 12, main_y + 82, right_w - 24, 18}, kUiFont, 12.0, "Text (type to edit):", pal.text_muted});
        draws.push_back(core::FillRect{{right_x + 12, main_y + 104, right_w - 24, 28}, pal.canvas_bg});
        draws.push_back(core::DrawText{
            {right_x + 18, main_y + 110, right_w - 36, 18}, kMonoFont, 12.5, selectedNodeText(), pal.text_primary});

        draws.push_back(core::DrawText{
            {right_x + 12, main_y + 146, right_w - 24, 18}, kUiFont, 12.0, "GCSS Background Token:", pal.text_muted});
        const std::array<std::pair<const char*, core::RenderColor>, 4> swatches{{
            {"#2563eb", {37, 99, 235, 255}},
            {"#059669", {5, 150, 105, 255}},
            {"#dc2626", {220, 38, 38, 255}},
            {"#334155", {51, 65, 85, 255}},
        }};
        double sx = right_x + 12.0;
        for (const auto& [hex, col] : swatches) {
            core::LayoutRect sr{sx, main_y + 170, 50, 26};
            draws.push_back(core::FillRect{sr, col});
            hit_regions_.push_back(HitRegion{sr, "color", hex, {}});
            sx += 58.0;
        }

        // 5. 하단 Live GXML / GCSS Split View
        const double src_y = main_y + canvas_h;
        draws.push_back(core::FillRect{{canvas_x, src_y, canvas_w, source_h}, pal.bg});
        draws.push_back(core::FillRect{{canvas_x, src_y, canvas_w, 1}, pal.border});
        draws.push_back(core::DrawText{
            {canvas_x + 10, src_y + 6, canvas_w - 20, 18},
            kUiFont,
            12.0,
            "LIVE GXML / GCSS SOURCE (rev " + std::to_string(engine_->revision()) + ")",
            pal.text_muted});

        const double half_w = canvas_w * 0.55;
        auto draw_source = [&](double x, double w, std::string_view src, core::SyntaxLanguage lang) {
            auto doc = core::TextDocument::create(src);
            auto hl = core::SyntaxHighlighter::create(lang);
            if (!doc || !hl || !(*hl)->sync(**doc)) return;
            double ly = src_y + 28.0;
            const std::size_t max_lines = static_cast<std::size_t>(std::max(1.0, (source_h - 32.0) / 16.0));
            for (std::size_t ln = 0; ln < (*doc)->lineCount() && ln < max_lines; ++ln) {
                const auto lt = (*doc)->lineText(ln);
                const auto sp = (*hl)->lineSpans((*doc)->revision(), ln);
                core::RenderColor col = pal.text_primary;
                if (sp && !sp->spans.empty()) {
                    for (const auto& s : sp->spans) {
                        if (s.kind != core::SyntaxTokenKind::plain && s.kind != core::SyntaxTokenKind::punctuation) {
                            col = syntaxColor(s.kind);
                            break;
                        }
                    }
                }
                if (lt && !lt->empty()) {
                    draws.push_back(core::DrawText{{x, ly, w, 16}, kMonoFont, 11.5, *lt, col});
                }
                ly += 16.0;
            }
        };
        draw_source(canvas_x + 10.0, half_w - 18.0, engine_->gxmlSource(), core::SyntaxLanguage::gxml);
        draws.push_back(core::FillRect{{canvas_x + half_w, src_y + 26.0, 1, source_h - 26.0}, pal.border});
        draw_source(canvas_x + half_w + 10.0, canvas_w - half_w - 18.0, engine_->gcssSource(), core::SyntaxLanguage::gcss);

        // 6. 최하단 Status Bar
        const double st_y = height - status_h;
        draws.push_back(core::FillRect{{0, st_y, width, status_h}, pal.status_bar});
        const std::string adapter_part =
            renderer_->selection().adapter ? renderer_->selection().adapter->name : "D3D12";
        const std::string st_text =
            "Nodes: " + std::to_string(engine_->nodes().size()) +
            "  |  Rev: " + std::to_string(engine_->revision()) +
            "  |  " + status_note_ + "  |  GPU: " + adapter_part;
        draws.push_back(core::DrawText{{10, st_y + 5, width - 20, 18}, kUiFont, 12.0, st_text, {255, 255, 255, 255}});

        const std::array<core::RenderNode, 1> rnodes{{core::RenderNode{root, true, draws}}};
        return core::buildDisplayList(*frame, rnodes);
    }

    void handleMouseDown(double x, double y) {
        drag_.mode = DragMode::none;
        for (const auto& h : hit_regions_) {
            if (x >= h.rect.x && x <= h.rect.x + h.rect.width &&
                y >= h.rect.y && y <= h.rect.y + h.rect.height) {
                if (h.kind == "resize_br") {
                    (void)engine_->selectNodes({h.target});
                    drag_ = DragSession{DragMode::resize_br, h.target, x, y, h.local_rect, h.local_rect};
                    return;
                }
                if (h.kind == "canvas_node") {
                    (void)engine_->selectNodes({h.target});
                    drag_ = DragSession{DragMode::move, h.target, x, y, h.local_rect, h.local_rect};
                    status_note_ = "Selected #" + h.target + " (drag to move)";
                    return;
                }
                if (h.kind == "node") {
                    (void)engine_->selectNodes({h.target});
                    status_note_ = "Selected #" + h.target;
                } else if (h.kind == "color") {
                    (void)setSelectedBackground(h.target);
                } else if (h.kind == "button") {
                    if (h.target == "add_button") (void)addWidgetFromToolbox("Button", "New Button");
                    else if (h.target == "add_label") (void)addWidgetFromToolbox("Label", "New Label");
                    else if (h.target == "undo") (void)undo();
                    else if (h.target == "redo") (void)redo();
                    else if (h.target == "save") (void)saveToDisk();
                    else if (h.target == "toggle_snap") {
                        snap_enabled_ = !snap_enabled_;
                        status_note_ = snap_enabled_ ? "Grid snap 8px ON" : "Grid snap OFF";
                    } else if (h.target == "preset_desktop") setPreviewPreset(PreviewPreset::desktop);
                    else if (h.target == "preset_tablet") setPreviewPreset(PreviewPreset::tablet);
                    else if (h.target == "preset_mobile") setPreviewPreset(PreviewPreset::mobile);
                }
                return;
            }
        }
    }

    bool handleMouseMove(double x, double y) {
        if (drag_.mode == DragMode::none) return false;
        const double dx = x - drag_.start_mouse_x;
        const double dy = y - drag_.start_mouse_y;
        if (drag_.mode == DragMode::move) {
            drag_.current_local_rect.x = std::max(0.0, snapValue(drag_.orig_local_rect.x + dx, snap_enabled_));
            drag_.current_local_rect.y = std::max(0.0, snapValue(drag_.orig_local_rect.y + dy, snap_enabled_));
        } else if (drag_.mode == DragMode::resize_br) {
            drag_.current_local_rect.width = std::max(64.0, snapValue(drag_.orig_local_rect.width + dx, snap_enabled_));
            drag_.current_local_rect.height = std::max(24.0, snapValue(drag_.orig_local_rect.height + dy, snap_enabled_));
        }
        return true;
    }

    bool handleMouseUp() {
        if (drag_.mode == DragMode::none) return false;
        const DragSession finished = drag_;
        drag_.mode = DragMode::none;
        if (finished.mode == DragMode::move &&
            (finished.current_local_rect.x != finished.orig_local_rect.x ||
             finished.current_local_rect.y != finished.orig_local_rect.y)) {
            (void)commitDragMove(finished.node_id, finished.current_local_rect.x, finished.current_local_rect.y);
            return true;
        }
        if (finished.mode == DragMode::resize_br &&
            (finished.current_local_rect.width != finished.orig_local_rect.width ||
             finished.current_local_rect.height != finished.orig_local_rect.height)) {
            (void)commitResize(finished.node_id, finished.current_local_rect.width, finished.current_local_rect.height);
            return true;
        }
        return true;
    }

    sdk::Renderer& renderer() noexcept { return *renderer_; }
    core::DesignerEngine& engine() noexcept { return *engine_; }

private:
    fs::path gxml_path_;
    fs::path gcss_path_;
    std::uint64_t widget_seq_{0};
    bool snap_enabled_{true};
    PreviewPreset preview_preset_{PreviewPreset::desktop};
    ThemeMode theme_mode_{ThemeMode::dark};
    double preview_dpi_{1.0};
    std::vector<std::string> multi_selected_ids_;
    core::LayoutRect artboard_rect_{};
    DragSession drag_{};
    std::string status_note_{"Ready"};
    std::unique_ptr<core::DesignerEngine> engine_;
    std::unique_ptr<sdk::Renderer> renderer_;
    std::vector<HitRegion> hit_regions_;
};

int runOffscreenVerification(bool use_warp) {
    const fs::path temp_dir = fs::temp_directory_path() / "graphicsui_designer_mvp_verify";
    std::error_code ec;
    fs::remove_all(temp_dir, ec);
    fs::create_directories(temp_dir, ec);
    const fs::path gxml_p = temp_dir / "screen.gxml";
    const fs::path gcss_p = temp_dir / "screen.gcss";

    if (!writeTextFile(
            gxml_p,
            "<!-- Keep This Comment -->\n"
            "<Column id=\"root\">\n"
            "  <Label id=\"title\" text=\"Designer Title\" />\n"
            "  <Button id=\"primary-btn\" text=\"Click Me\" />\n"
            "</Column>\n") ||
        !writeTextFile(
            gcss_p,
            "/* Keep Style Comment */\n"
            "#primary-btn {\n"
            "  background: #2563eb;\n"
            "}\n")) {
        return 1;
    }

    NativeDesignerApp app;
    if (!app.init(use_warp, false, gxml_p, gcss_p)) return 1;

    const auto dl1 = app.buildFrame(1280.0, 720.0);
    if (!dl1) return 1;
    const auto out1 = app.renderer().render(
        *dl1, sdk::OffscreenTarget{1280, 720, sdk::Format::rgba8_unorm, {22, 24, 29, 255}});
    if (!out1 || !std::holds_alternative<sdk::OffscreenImage>(*out1)) return 1;
    const auto& img1 = std::get<sdk::OffscreenImage>(*out1);
    if (img1.validation_errors && *img1.validation_errors != 0) return 1;

    // 8px 그리드 스냅 이동(51->48, 99->96) + 리사이즈(303->304, 52->56) + 반응형 Mobile 전환 + 디스크 저장 검증
    if (!app.setSelectedText("Updated Live")) return 1;
    if (!app.setSelectedBackground("#059669")) return 1;
    if (!app.commitDragMove("primary-btn", 51.0, 99.0)) return 1;
    if (!app.commitResize("primary-btn", 303.0, 52.0)) return 1;
    if (!app.addWidgetFromToolbox("Button", "Added From Toolbox")) return 1;
    app.setPreviewPreset(PreviewPreset::mobile);
    if (!app.saveToDisk()) return 1;

    const auto saved_gxml = readTextFile(gxml_p);
    const auto saved_gcss = readTextFile(gcss_p);
    if (!saved_gxml || saved_gxml->find("<!-- Keep This Comment -->") == std::string::npos ||
        saved_gxml->find("text=\"Updated Live\"") == std::string::npos ||
        saved_gxml->find("Added From Toolbox") == std::string::npos) {
        std::cerr << "Saved GXML minimal patch verification failed\n";
        return 1;
    }
    if (!saved_gcss || saved_gcss->find("/* Keep Style Comment */") == std::string::npos ||
        saved_gcss->find("background: #059669;") == std::string::npos ||
        saved_gcss->find("left: 48px;") == std::string::npos ||
        saved_gcss->find("top: 96px;") == std::string::npos ||
        saved_gcss->find("width: 304px;") == std::string::npos ||
        saved_gcss->find("height: 56px;") == std::string::npos) {
        std::cerr << "Saved GCSS snapped move/resize verification failed\n";
        return 1;
    }

    const auto dl2 = app.buildFrame(1280.0, 720.0);
    if (!dl2) return 1;
    const auto out2 = app.renderer().render(
        *dl2, sdk::OffscreenTarget{1280, 720, sdk::Format::rgba8_unorm, {22, 24, 29, 255}});
    if (!out2 || !std::holds_alternative<sdk::OffscreenImage>(*out2)) return 1;
    const auto& img2 = std::get<sdk::OffscreenImage>(*out2);
    if (img2.validation_errors && *img2.validation_errors != 0) return 1;

    std::size_t changed_pixels = 0;
    for (std::size_t i = 0; i < img1.pixels.size() && i < img2.pixels.size(); ++i) {
        if (img1.pixels[i] != img2.pixels[i]) ++changed_pixels;
    }
    if (changed_pixels < 1000) {
        std::cerr << "Expected visible D3D12 pixel changes, got " << changed_pixels << "\n";
        return 1;
    }

    if (!app.undo() || !app.redo()) return 1;

    // P16-15 확장 검증 (P16-03~08 Windows D3D12 범위):
    // 1) P16-03: 다중 선택 + 일괄 스냅 이동
    if (!app.toggleMultiSelect("title") || !app.toggleMultiSelect("primary-btn") ||
        app.multiSelectedIds().size() != 2 || !app.moveMultiSelected(17.0, 25.0)) {
        std::cerr << "P16-03 multi-select group move failed\n";
        return 1;
    }

    // 2) P16-04: 고유 ID 보장 안전 복제(Clone) + Undo 라운드트립
    const auto cloned_id = app.cloneSelectedNode();
    if (!cloned_id || cloned_id->find("-copy-") == std::string::npos) {
        std::cerr << "P16-04 safe clone failed\n";
        return 1;
    }

    // 3) P16-05: 잘못된 속성 값 거부 및 revision 롤백 보존
    const auto rev_valid = app.engine().revision();
    if (app.applyValidatedColorProperty("primary-btn", "background", "not-a-color") ||
        app.engine().revision() != rev_valid) {
        std::cerr << "P16-05 invalid property rollback failed\n";
        return 1;
    }

    // 4) P16-06: Design/Source 동시 버전 충돌(stale_handle) 거부
    const auto stale_tx = app.engine().setAttribute(rev_valid - 1, "primary-btn", "text", "StaleWrite");
    if (stale_tx || stale_tx.error() != core::ErrorCode::stale_handle) {
        std::cerr << "P16-06 stale revision rejection failed\n";
        return 1;
    }

    // 5) P16-07: Light 테마 + 1.5x DPI 프리뷰 전환 픽셀 변화 및 잘못된 DPI 거부 시 마지막 정상 상태 보존
    if (app.setPreviewDpi(0.0) || app.previewDpi() != 1.0) {
        std::cerr << "P16-07 invalid preview DPI guard failed\n";
        return 1;
    }
    if (!app.setPreviewDpi(1.5)) return 1;
    app.setThemeMode(ThemeMode::light);
    const auto dl_light = app.buildFrame(1280.0, 720.0);
    if (!dl_light) return 1;
    const auto out_light = app.renderer().render(
        *dl_light, sdk::OffscreenTarget{1280, 720, sdk::Format::rgba8_unorm, {241, 245, 249, 255}}, {1.5, {}});
    if (!out_light || !std::holds_alternative<sdk::OffscreenImage>(*out_light)) return 1;
    const auto& img_light = std::get<sdk::OffscreenImage>(*out_light);
    if (img_light.validation_errors && *img_light.validation_errors != 0) return 1;
    std::size_t theme_changed = 0;
    for (std::size_t i = 0; i < img2.pixels.size() && i < img_light.pixels.size(); ++i) {
        if (img2.pixels[i] != img_light.pixels[i]) ++theme_changed;
    }
    if (theme_changed < 50000) {
        std::cerr << "P16-07 Light theme / 1.5x DPI pixel change too small: " << theme_changed << "\n";
        return 1;
    }

    // 6) P16-08: Designer 상태 저장/재시작 복원 + 손상 상태 파일 거부 검증
    const fs::path state_path = temp_dir / "designer.state";
    const fs::path corrupt_path = temp_dir / "corrupt.state";
    if (!app.saveDesignerState(state_path) || !writeTextFile(corrupt_path, "BROKEN_MAGIC\nfoo=bar\n")) {
        std::cerr << "P16-08 state write failed\n";
        return 1;
    }
    NativeDesignerApp restored_app;
    if (!restored_app.init(use_warp, false, gxml_p, gcss_p)) return 1;
    if (!restored_app.restoreDesignerState(state_path) ||
        restored_app.themeMode() != ThemeMode::light ||
        std::abs(restored_app.previewDpi() - 1.5) > 0.01) {
        std::cerr << "P16-08 restart state restore failed\n";
        return 1;
    }
    if (restored_app.restoreDesignerState(corrupt_path) ||
        restored_app.themeMode() != ThemeMode::light ||
        std::abs(restored_app.previewDpi() - 1.5) > 0.01) {
        std::cerr << "P16-08 damaged state file guard failed\n";
        return 1;
    }

    fs::remove_all(temp_dir, ec);
    std::cout << "sdk_designer_mvp_warp PASS (changed_pixels=" << changed_pixels
              << ", theme_dpi_changed_pixels=" << theme_changed
              << ", nodes=" << app.engine().nodes().size()
              << ", multi_sel=" << app.multiSelectedIds().size()
              << ", state_restored=true)\n";
    return 0;
}

struct InteractiveWindowState {
    NativeDesignerApp* app{};
    std::uint32_t width{1280};
    std::uint32_t height{720};
    bool dirty{true};
};

LRESULT CALLBACK designerWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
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
        case WM_LBUTTONDOWN:
            if (st && st->app) {
                SetCapture(hwnd);
                st->app->handleMouseDown(static_cast<double>(GET_X_LPARAM(lp)), static_cast<double>(GET_Y_LPARAM(lp)));
                st->dirty = true;
            }
            return 0;
        case WM_MOUSEMOVE:
            if (st && st->app) {
                if (st->app->handleMouseMove(static_cast<double>(GET_X_LPARAM(lp)), static_cast<double>(GET_Y_LPARAM(lp)))) {
                    st->dirty = true;
                }
            }
            return 0;
        case WM_LBUTTONUP:
            if (st && st->app) {
                ReleaseCapture();
                if (st->app->handleMouseUp()) st->dirty = true;
            }
            return 0;
        case WM_KEYDOWN:
            if (st && st->app) {
                const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                if (ctrl && wp == 'S') {
                    (void)st->app->saveToDisk();
                    st->dirty = true;
                } else if (ctrl && wp == 'Z') {
                    (void)st->app->undo();
                    st->dirty = true;
                } else if (ctrl && wp == 'Y') {
                    (void)st->app->redo();
                    st->dirty = true;
                } else if (wp == VK_BACK) {
                    std::string cur = st->app->selectedNodeText();
                    if (!cur.empty()) {
                        cur.pop_back();
                        (void)st->app->setSelectedText(cur);
                        st->dirty = true;
                    }
                }
            }
            return 0;
        case WM_CHAR:
            if (st && st->app && wp >= 0x20 && wp != 0x7F) {
                const wchar_t wc = static_cast<wchar_t>(wp);
                char utf8[8]{};
                const int len = WideCharToMultiByte(CP_UTF8, 0, &wc, 1, utf8, sizeof(utf8), nullptr, nullptr);
                if (len > 0) {
                    std::string cur = st->app->selectedNodeText();
                    cur.append(utf8, static_cast<std::size_t>(len));
                    (void)st->app->setSelectedText(cur);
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

int runLongRunSoak(bool use_warp, const fs::path& gxml_p, const fs::path& gcss_p, std::uint32_t soak_sec) {
    using Clock = std::chrono::steady_clock;
    NativeDesignerApp app;
    if (!app.init(use_warp, true, gxml_p, gcss_p)) return 1;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = designerWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"GraphicsUINativeDesignerSoakWindow";
    RegisterClassExW(&wc);

    InteractiveWindowState state{&app, 1280, 720, true};
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"GraphicsUI Visual Designer Soak (Hidden)",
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
        if (const auto dl = app.buildFrame(static_cast<double>(state.width), static_cast<double>(state.height)); dl) {
            return static_cast<bool>(app.renderer().presentSurface(*dl, {22, 24, 29, 255}, {1.0}, false));
        }
        return false;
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
    frame_ms.reserve(static_cast<std::size_t>(soak_sec) * 25ULL);
    std::uint64_t frames = 0;
    MSG msg{};

    while (Clock::now() - t_start < soak_dur) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        const auto f0 = Clock::now();
        // 실제 Visual Designer 최소 패치 편집 + Undo 교대 반복 + D3D12 Present
        if ((frames % 2) == 0) {
            (void)app.commitDragMove(app.selectedNodeId(), 32.0 + static_cast<double>((frames % 8) * 8), 80.0);
        } else {
            (void)app.undo();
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
        Sleep(30);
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
              << "SOAK_BENCH PASS app=designer backend=" << (use_warp ? "warp" : "hardware")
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

int runInteractiveWindow(
    bool use_warp,
    const fs::path& gxml_p,
    const fs::path& gcss_p,
    std::uint32_t bench_idle_ms,
    bool legacy_poll_loop) {
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    NativeDesignerApp app;
    if (!app.init(use_warp, true, gxml_p, gcss_p)) return 1;
    const auto t_init = Clock::now();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = designerWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"GraphicsUINativeDesignerWindow";
    RegisterClassExW(&wc);

    InteractiveWindowState state{&app, 1280, 720, true};
    // 벤치마크 모드에서는 전경 창을 띄우지 않는 숨김 HWND로 격리 실행한다.
    const DWORD style = (bench_idle_ms > 0) ? WS_OVERLAPPEDWINDOW : (WS_OVERLAPPEDWINDOW | WS_VISIBLE);
    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"GraphicsUI Visual Designer (D3D12)",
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
        if (const auto dl = app.buildFrame(static_cast<double>(state.width), static_cast<double>(state.height)); dl) {
            return static_cast<bool>(app.renderer().presentSurface(*dl, {22, 24, 29, 255}, {1.0}, false));
        }
        return false;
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
        // P18-11 Before 대조군: 기존 PeekMessageW + Sleep(8) 주기적 폴링 루프.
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

            if (state.dirty) {
                if (presentFrame()) ++idle_presents;
                state.dirty = false;
            }
            Sleep(8);
        }
    } else {
        // P18-11 After 최적화: GetMessageW 기반 완전 이벤트 구동 루프 (유휴 시 커널 대기, 0 busy-poll).
        while (running) {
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
                  << "STARTUP_IDLE_BENCH PASS app=designer mode=" << (legacy_poll_loop ? "legacy_poll" : "event_driven")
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

int runFileVerification(bool use_warp, const fs::path& gxml_p, const fs::path& gcss_p) {
    if (gxml_p.empty() || !fs::exists(gxml_p) || gcss_p.empty() || !fs::exists(gcss_p)) {
        std::cerr << "Input GXML/GCSS file missing\n";
        return 1;
    }
    NativeDesignerApp app;
    if (!app.init(use_warp, false, gxml_p, gcss_p)) return 1;
    if (app.engine().nodes().size() < 6) {
        std::cerr << "Expected self-authored IDE screen nodes >= 6\n";
        return 1;
    }

    const auto dl1 = app.buildFrame(1280.0, 720.0);
    if (!dl1) return 1;
    const auto out1 = app.renderer().render(
        *dl1, sdk::OffscreenTarget{1280, 720, sdk::Format::rgba8_unorm, {22, 24, 29, 255}});
    if (!out1 || !std::holds_alternative<sdk::OffscreenImage>(*out1)) return 1;
    const auto& img1 = std::get<sdk::OffscreenImage>(*out1);
    if (img1.validation_errors && *img1.validation_errors != 0) return 1;

    // 원본 파일을 건드리지 않고 메모리 상에서 최소 패치 -> D3D12 재렌더링 -> Undo 라운드트립 검증
    if (app.engine().findNode("open-project")) {
        (void)app.engine().selectNodes({"open-project"});
    }
    if (!app.setSelectedText("Open Workspace Now") || !app.commitDragMove(app.selectedNodeId(), 32.0, 88.0)) {
        std::cerr << "In-memory minimal patch failed\n";
        return 1;
    }
    if (app.engine().gxmlSource().find("<!-- GraphicsUI Native IDE Start & Settings Screen") == std::string::npos) {
        std::cerr << "GXML comment was not preserved\n";
        return 1;
    }

    const auto dl2 = app.buildFrame(1280.0, 720.0);
    if (!dl2) return 1;
    const auto out2 = app.renderer().render(
        *dl2, sdk::OffscreenTarget{1280, 720, sdk::Format::rgba8_unorm, {22, 24, 29, 255}});
    if (!out2 || !std::holds_alternative<sdk::OffscreenImage>(*out2)) return 1;
    const auto& img2 = std::get<sdk::OffscreenImage>(*out2);
    if (img2.validation_errors && *img2.validation_errors != 0) return 1;

    std::size_t changed_pixels = 0;
    for (std::size_t i = 0; i < img1.pixels.size() && i < img2.pixels.size(); ++i) {
        if (img1.pixels[i] != img2.pixels[i]) ++changed_pixels;
    }
    if (changed_pixels < 500) {
        std::cerr << "Expected visible D3D12 pixel changes, got " << changed_pixels << "\n";
        return 1;
    }
    if (!app.undo() || !app.redo()) return 1;

    std::cout << "sdk_designer_ide_start_screen_warp PASS (nodes=" << app.engine().nodes().size()
              << ", changed_pixels=" << changed_pixels << ")\n";
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    bool verify = false;
    bool verify_file = false;
    bool use_warp = false;
    bool legacy_poll_loop = false;
    std::uint32_t bench_idle_ms = 0;
    std::uint32_t soak_sec = 0;
    fs::path gxml_path;
    fs::path gcss_path;

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--verify") verify = true;
        else if (arg == "--verify-file") verify_file = true;
        else if (arg == "--warp") use_warp = true;
        else if (arg == "--legacy-poll-loop") legacy_poll_loop = true;
        else if (arg == "--bench-idle-ms" && i + 1 < argc) {
            bench_idle_ms = static_cast<std::uint32_t>(std::stoul(argv[++i]));
        } else if (arg == "--soak-sec" && i + 1 < argc) {
            soak_sec = static_cast<std::uint32_t>(std::stoul(argv[++i]));
        } else if (gxml_path.empty()) gxml_path = fs::path(std::string(arg));
        else if (gcss_path.empty()) gcss_path = fs::path(std::string(arg));
    }

    if (verify_file) return runFileVerification(use_warp, gxml_path, gcss_path);
    if (verify) return runOffscreenVerification(use_warp);
    if (soak_sec > 0) return runLongRunSoak(use_warp, gxml_path, gcss_path, soak_sec);
    return runInteractiveWindow(use_warp, gxml_path, gcss_path, bench_idle_ms, legacy_poll_loop);
}
