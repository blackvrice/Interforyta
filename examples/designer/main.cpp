#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <windowsx.h>

#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/designer_engine.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/syntax.hpp>
#include <graphics-ui/core/text_document.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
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

struct Palette {
    core::RenderColor bg{22, 24, 29, 255};
    core::RenderColor panel{28, 31, 38, 255};
    core::RenderColor toolbar{34, 38, 46, 255};
    core::RenderColor canvas_bg{16, 18, 22, 255};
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

// 간단한 #RRGGBB 파서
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

// 시작 태그 문자열에서 특정 속성 값 추출
std::string extractAttr(std::string_view open_tag, std::string_view name) {
    const std::string needle = std::string(name) + "=\"";
    const std::size_t pos = open_tag.find(needle);
    if (pos == std::string_view::npos) return {};
    const std::size_t start = pos + needle.size();
    const std::size_t end = open_tag.find('"', start);
    if (end == std::string_view::npos) return {};
    return std::string(open_tag.substr(start, end - start));
}

// GCSS에서 #id 선택자의 background 색상을 조회
std::unordered_map<std::string, core::RenderColor> parseBackgroundById(std::string_view gcss) {
    std::unordered_map<std::string, core::RenderColor> out;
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
            const std::string_view body = gcss.substr(open + 1, close - open - 1);
            const std::size_t bp = body.find("background:");
            if (bp != std::string_view::npos) {
                const std::size_t semi = body.find(';', bp + 11);
                const std::string_view val = body.substr(bp + 11, (semi == std::string_view::npos ? body.size() : semi) - (bp + 11));
                if (const auto col = parseHexColor(val); col) {
                    out[std::string(sel.substr(1))] = *col;
                }
            }
        }
        i = close + 1;
    }
    return out;
}

struct HitRegion {
    core::LayoutRect rect;
    std::string kind;   // "button", "node", "color"
    std::string target; // action, node_id, hex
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
        opts.backend = sdk::Backend::d3d12;
        opts.adapter_class = use_warp ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
        opts.surface = presentation_mode ? sdk::SurfaceKind::presentation : sdk::SurfaceKind::offscreen;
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
        const Palette pal;

        const double toolbar_h = 38.0;
        const double status_h = 26.0;
        const double left_w = 240.0;
        const double right_w = 260.0;
        const double source_h = std::min(210.0, height * 0.30);
        const double main_y = toolbar_h;
        const double main_h = std::max(160.0, height - toolbar_h - status_h);
        const double canvas_x = left_w;
        const double canvas_w = std::max(240.0, width - left_w - right_w);
        const double canvas_h = std::max(140.0, main_h - source_h);
        const double right_x = width - right_w;

        // 1. 배경 및 상단 툴바
        draws.push_back(core::FillRect{{0, 0, width, height}, pal.bg});
        draws.push_back(core::FillRect{{0, 0, width, toolbar_h}, pal.toolbar});
        draws.push_back(core::FillRect{{0, toolbar_h - 1, width, 1}, pal.border});
        draws.push_back(core::DrawText{
            {12, 9, 360, 22}, kUiFont, 14.0, "GraphicsUI Visual Designer (D3D12)", pal.text_primary});

        auto add_btn = [&](double x, double w, std::string_view label, std::string_view act) {
            core::LayoutRect r{x, 6, w, 26};
            draws.push_back(core::FillRect{r, pal.button_bg});
            draws.push_back(core::DrawText{{x + 10, 10, w - 16, 20}, kUiFont, 12.0, std::string(label), pal.text_primary});
            hit_regions_.push_back(HitRegion{r, "button", std::string(act)});
        };
        add_btn(width - 426.0, 92.0, "+ Button", "add_button");
        add_btn(width - 326.0, 86.0, "+ Label", "add_label");
        add_btn(width - 232.0, 70.0, "Undo", "undo");
        add_btn(width - 154.0, 70.0, "Redo", "redo");
        add_btn(width - 76.0, 66.0, "Save", "save");

        // 2. 좌측 Component Tree 패널
        draws.push_back(core::FillRect{{0, main_y, left_w, main_h}, pal.panel});
        draws.push_back(core::FillRect{{left_w - 1, main_y, 1, main_h}, pal.border});
        draws.push_back(core::DrawText{{10, main_y + 8, left_w - 20, 18}, kUiFont, 12.0, "COMPONENT TREE", pal.text_muted});

        const std::string sel_id = selectedNodeId();
        double ty = main_y + 32.0;
        for (const auto& n : engine_->nodes()) {
            const double indent = n.parent_id ? 16.0 : 0.0;
            const core::LayoutRect row{6, ty, left_w - 14, 22};
            if (n.id == sel_id) draws.push_back(core::FillRect{row, pal.item_selected});
            const std::string label = "<" + n.tag + ">  #" + n.id;
            draws.push_back(core::DrawText{{12 + indent, ty + 3, left_w - 26 - indent, 18}, kUiFont, 12.0, label, pal.text_primary});
            hit_regions_.push_back(HitRegion{row, "node", n.id});
            ty += 24.0;
        }

        // 3. 중앙 Live Preview Canvas
        draws.push_back(core::FillRect{{canvas_x, main_y, canvas_w, canvas_h}, pal.canvas_bg});
        draws.push_back(core::DrawText{{canvas_x + 12, main_y + 8, 220, 18}, kUiFont, 12.0, "LIVE PREVIEW CANVAS", pal.text_muted});

        const auto bg_map = parseBackgroundById(engine_->gcssSource());
        const double art_x = canvas_x + 36.0;
        const double art_y = main_y + 36.0;
        const double art_w = std::max(180.0, canvas_w - 72.0);
        const double art_h = std::max(120.0, canvas_h - 56.0);
        draws.push_back(core::FillRect{{art_x, art_y, art_w, art_h}, {30, 34, 42, 255}});
        draws.push_back(core::FillRect{{art_x, art_y, art_w, 2}, pal.border});

        double wy = art_y + 20.0;
        for (const auto& n : engine_->nodes()) {
            if (n.id == "root") continue;
            const std::string_view open_tag(
                engine_->gxmlSource().data() + n.start_byte,
                n.open_tag_end_byte - n.start_byte);
            const std::string text = extractAttr(open_tag, "text");
            const double wh = (n.tag == "Button") ? 38.0 : 28.0;
            const double ww = std::min(art_w - 40.0, (n.tag == "Button") ? 260.0 : art_w - 40.0);
            const core::LayoutRect wr{art_x + 20.0, wy, ww, wh};

            core::RenderColor fill = (n.tag == "Button") ? core::RenderColor{46, 86, 152, 255}
                                                         : core::RenderColor{36, 40, 49, 255};
            if (const auto it = bg_map.find(n.id); it != bg_map.end()) fill = it->second;
            draws.push_back(core::FillRect{wr, fill});
            draws.push_back(core::DrawText{
                {wr.x + 12.0, wr.y + (wh - 16.0) * 0.5, ww - 24.0, 18.0},
                kUiFont,
                n.tag == "Button" ? 13.5 : 15.0,
                text.empty() ? n.id : text,
                {248, 250, 252, 255}});

            if (n.id == sel_id) {
                // 선택 기즈모 외곽선 + 4개 코너 핸들
                draws.push_back(core::FillRect{{wr.x - 2, wr.y - 2, wr.width + 4, 2}, pal.accent});
                draws.push_back(core::FillRect{{wr.x - 2, wr.y + wr.height, wr.width + 4, 2}, pal.accent});
                draws.push_back(core::FillRect{{wr.x - 2, wr.y - 2, 2, wr.height + 4}, pal.accent});
                draws.push_back(core::FillRect{{wr.x + wr.width, wr.y - 2, 2, wr.height + 4}, pal.accent});
                draws.push_back(core::FillRect{{wr.x - 4, wr.y - 4, 6, 6}, {255, 255, 255, 255}});
                draws.push_back(core::FillRect{{wr.x + wr.width - 2, wr.y - 4, 6, 6}, {255, 255, 255, 255}});
                draws.push_back(core::FillRect{{wr.x - 4, wr.y + wr.height - 2, 6, 6}, {255, 255, 255, 255}});
                draws.push_back(core::FillRect{{wr.x + wr.width - 2, wr.y + wr.height - 2, 6, 6}, {255, 255, 255, 255}});
            }

            hit_regions_.push_back(HitRegion{wr, "node", n.id});
            wy += wh + 14.0;
        }

        // 4. 우측 Property & GCSS Inspector 패널
        draws.push_back(core::FillRect{{right_x, main_y, right_w, main_h}, pal.panel});
        draws.push_back(core::FillRect{{right_x, main_y, 1, main_h}, pal.border});
        draws.push_back(core::DrawText{{right_x + 12, main_y + 8, right_w - 24, 18}, kUiFont, 12.0, "INSPECTOR", pal.text_muted});
        draws.push_back(core::DrawText{
            {right_x + 12, main_y + 36, right_w - 24, 18}, kUiFont, 12.5, "Selected: #" + sel_id, pal.text_primary});
        draws.push_back(core::DrawText{
            {right_x + 12, main_y + 62, right_w - 24, 18}, kUiFont, 12.0, "Text (type to edit):", pal.text_muted});
        draws.push_back(core::FillRect{{right_x + 12, main_y + 84, right_w - 24, 28}, pal.canvas_bg});
        draws.push_back(core::DrawText{
            {right_x + 18, main_y + 90, right_w - 36, 18}, kMonoFont, 12.5, selectedNodeText(), pal.text_primary});

        draws.push_back(core::DrawText{
            {right_x + 12, main_y + 128, right_w - 24, 18}, kUiFont, 12.0, "GCSS Background Token:", pal.text_muted});
        const std::array<std::pair<const char*, core::RenderColor>, 4> swatches{{
            {"#2563eb", {37, 99, 235, 255}},
            {"#059669", {5, 150, 105, 255}},
            {"#dc2626", {220, 38, 38, 255}},
            {"#334155", {51, 65, 85, 255}},
        }};
        double sx = right_x + 12.0;
        for (const auto& [hex, col] : swatches) {
            core::LayoutRect sr{sx, main_y + 152, 50, 26};
            draws.push_back(core::FillRect{sr, col});
            hit_regions_.push_back(HitRegion{sr, "color", hex});
            sx += 58.0;
        }

        // 5. 하단 Design/Source Split View (실시간 GXML + GCSS 구문 강조)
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

    void handleClick(double x, double y) {
        for (const auto& h : hit_regions_) {
            if (x >= h.rect.x && x <= h.rect.x + h.rect.width &&
                y >= h.rect.y && y <= h.rect.y + h.rect.height) {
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
                }
                return;
            }
        }
    }

    sdk::Renderer& renderer() noexcept { return *renderer_; }
    core::DesignerEngine& engine() noexcept { return *engine_; }

private:
    fs::path gxml_path_;
    fs::path gcss_path_;
    std::uint64_t widget_seq_{0};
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

    // 양방향 최소 패치(속성 + GCSS 색상 + Toolbox 위젯 추가 + 디스크 저장 + 주석 보존)
    if (!app.setSelectedText("Updated Live")) return 1;
    if (!app.setSelectedBackground("#059669")) return 1;
    if (!app.addWidgetFromToolbox("Button", "Added From Toolbox")) return 1;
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
        saved_gcss->find("background: #059669;") == std::string::npos) {
        std::cerr << "Saved GCSS minimal patch verification failed\n";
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

    // Undo / Redo 확인
    if (!app.undo() || !app.redo()) return 1;

    fs::remove_all(temp_dir, ec);
    std::cout << "sdk_designer_mvp_warp PASS (changed_pixels=" << changed_pixels
              << ", nodes=" << app.engine().nodes().size() << ")\n";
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
                st->app->handleClick(static_cast<double>(GET_X_LPARAM(lp)), static_cast<double>(GET_Y_LPARAM(lp)));
                st->dirty = true;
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
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

int runInteractiveWindow(bool use_warp, const fs::path& gxml_p, const fs::path& gcss_p) {
    NativeDesignerApp app;
    if (!app.init(use_warp, true, gxml_p, gcss_p)) return 1;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = designerWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"GraphicsUINativeDesignerWindow";
    RegisterClassExW(&wc);

    InteractiveWindowState state{&app, 1280, 720, true};
    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"GraphicsUI Visual Designer (D3D12)",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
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

    MSG msg{};
    bool running = true;
    while (running) {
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
            if (const auto dl = app.buildFrame(static_cast<double>(state.width), static_cast<double>(state.height)); dl) {
                (void)app.renderer().presentSurface(*dl, {22, 24, 29, 255}, {1.0}, false);
            }
            state.dirty = false;
        }
        Sleep(8);
    }

    (void)app.renderer().detachSurface();
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    bool verify = false;
    bool use_warp = false;
    fs::path gxml_path;
    fs::path gcss_path;

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--verify") verify = true;
        else if (arg == "--warp") use_warp = true;
        else if (gxml_path.empty()) gxml_path = fs::path(std::string(arg));
        else if (gcss_path.empty()) gcss_path = fs::path(std::string(arg));
    }

    if (verify) return runOffscreenVerification(use_warp);
    return runInteractiveWindow(use_warp, gxml_path, gcss_path);
}
