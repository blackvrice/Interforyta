#include <graphics-ui/core/gxml_diagnostics.hpp>

#include <algorithm>
#include <cctype>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace graphics_ui::core {
namespace {

std::pair<std::uint32_t, std::uint32_t> offsetToLineCol(std::string_view text, std::size_t offset) noexcept {
    std::uint32_t line = 1;
    std::uint32_t col = 1;
    const std::size_t limit = std::min(offset, text.size());
    for (std::size_t i = 0; i < limit; ++i) {
        if (text[i] == '\n') {
            ++line;
            col = 1;
        } else {
            ++col;
        }
    }
    return {line, col};
}

std::string jsonEscape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default: out.push_back(c); break;
        }
    }
    return out;
}

std::string_view trimView(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
    return sv;
}

void diagnoseGxml(std::string_view path, std::string_view gxml, std::vector<GxmlDiagnostic>& out) {
    struct TagEntry {
        std::string name;
        std::size_t offset{0};
    };
    std::vector<TagEntry> stack;
    std::unordered_set<std::string> seen_ids;
    std::size_t i = 0;

    while (i < gxml.size()) {
        if (gxml[i] != '<') {
            ++i;
            continue;
        }
        if (gxml.substr(i).starts_with("<!--")) {
            const auto end_c = gxml.find("-->", i + 4);
            if (end_c == std::string_view::npos) {
                const auto [ln, col] = offsetToLineCol(gxml, i);
                out.push_back({std::string(path), ln, col, "GXML006", GxmlDiagnosticSeverity::error,
                               "Unclosed XML comment", {"Add closing '-->'"}});
                return;
            }
            i = end_c + 3;
            continue;
        }
        if (gxml.substr(i).starts_with("<?")) {
            const auto end_pi = gxml.find("?>", i + 2);
            if (end_pi == std::string_view::npos) {
                const auto [ln, col] = offsetToLineCol(gxml, i);
                out.push_back({std::string(path), ln, col, "GXML006", GxmlDiagnosticSeverity::error,
                               "Unclosed XML declaration", {"Add closing '?>'"}});
                return;
            }
            i = end_pi + 2;
            continue;
        }

        const std::size_t tag_start = i;
        ++i;
        if (i < gxml.size() && gxml[i] == '/') {
            ++i;
            const auto close = gxml.find('>', i);
            if (close == std::string_view::npos) {
                const auto [ln, col] = offsetToLineCol(gxml, tag_start);
                out.push_back({std::string(path), ln, col, "GXML002", GxmlDiagnosticSeverity::error,
                               "Unclosed closing tag", {"Add '>'"}});
                return;
            }
            const std::string closing_name(trimView(gxml.substr(i, close - i)));
            if (stack.empty()) {
                const auto [ln, col] = offsetToLineCol(gxml, tag_start);
                out.push_back({std::string(path), ln, col, "GXML003", GxmlDiagnosticSeverity::error,
                               "Unexpected closing tag </" + closing_name + "> with no matching open tag",
                               {"Remove </" + closing_name + ">"}});
            } else if (stack.back().name != closing_name) {
                const auto [ln, col] = offsetToLineCol(gxml, tag_start);
                out.push_back({std::string(path), ln, col, "GXML001", GxmlDiagnosticSeverity::error,
                               "Mismatched closing tag </" + closing_name + ">, expected </" + stack.back().name + ">",
                               {"Replace with </" + stack.back().name + ">"}});
                stack.pop_back();
            } else {
                stack.pop_back();
            }
            i = close + 1;
            continue;
        }

        const auto close = gxml.find('>', i);
        if (close == std::string_view::npos) {
            const auto [ln, col] = offsetToLineCol(gxml, tag_start);
            out.push_back({std::string(path), ln, col, "GXML002", GxmlDiagnosticSeverity::error,
                           "Unclosed opening tag", {"Add '>' or '/>'"}});
            return;
        }
        std::string_view inside = trimView(gxml.substr(i, close - i));
        bool self_closing = false;
        if (inside.ends_with("/")) {
            self_closing = true;
            inside.remove_suffix(1);
            inside = trimView(inside);
        }
        std::size_t sp = 0;
        while (sp < inside.size() && !std::isspace(static_cast<unsigned char>(inside[sp]))) ++sp;
        const std::string tag_name(inside.substr(0, sp));

        // 중복 속성 및 중복 id 경고 검출.
        std::unordered_set<std::string> local_attrs;
        std::size_t p = sp;
        while (p < inside.size()) {
            while (p < inside.size() && std::isspace(static_cast<unsigned char>(inside[p]))) ++p;
            if (p >= inside.size()) break;
            const auto eq = inside.find('=', p);
            if (eq == std::string_view::npos) break;
            const std::string attr_key(trimView(inside.substr(p, eq - p)));
            if (!local_attrs.insert(attr_key).second) {
                const auto [ln, col] = offsetToLineCol(gxml, tag_start);
                out.push_back({std::string(path), ln, col, "GXML004", GxmlDiagnosticSeverity::error,
                               "Duplicate attribute '" + attr_key + "' on <" + tag_name + ">",
                               {"Remove duplicate '" + attr_key + "' attribute"}});
            }
            p = eq + 1;
            while (p < inside.size() && std::isspace(static_cast<unsigned char>(inside[p]))) ++p;
            if (p >= inside.size() || (inside[p] != '"' && inside[p] != '\'')) break;
            const char q = inside[p++];
            const auto end_q = inside.find(q, p);
            if (end_q == std::string_view::npos) break;
            const std::string attr_val(inside.substr(p, end_q - p));
            if (attr_key == "id" && !attr_val.empty()) {
                if (!seen_ids.insert(attr_val).second) {
                    const auto [ln, col] = offsetToLineCol(gxml, tag_start);
                    out.push_back({std::string(path), ln, col, "GXML101", GxmlDiagnosticSeverity::warning,
                                   "Duplicate element id '" + attr_val + "'",
                                   {"Use a unique id for <" + tag_name + ">"}});
                }
            }
            p = end_q + 1;
        }

        if (!self_closing && !tag_name.empty()) {
            stack.push_back({tag_name, tag_start});
        }
        i = close + 1;
    }

    for (auto it = stack.rbegin(); it != stack.rend(); ++it) {
        const auto [ln, col] = offsetToLineCol(gxml, it->offset);
        out.push_back({std::string(path), ln, col, "GXML002", GxmlDiagnosticSeverity::error,
                       "Unclosed tag <" + it->name + ">",
                       {"Add closing </" + it->name + ">"}});
    }
}

void diagnoseGcss(std::string_view path, std::string_view gcss, std::vector<GxmlDiagnostic>& out) {
    const auto& known_props = GxmlToolingMetadata::standardGcssProperties();
    std::unordered_set<std::string> known_set(known_props.begin(), known_props.end());

    std::size_t i = 0;
    while (i < gcss.size()) {
        while (i < gcss.size() && std::isspace(static_cast<unsigned char>(gcss[i]))) ++i;
        if (i >= gcss.size()) break;
        if (gcss.substr(i).starts_with("/*")) {
            const auto end_comment = gcss.find("*/", i + 2);
            if (end_comment == std::string_view::npos) {
                const auto [ln, col] = offsetToLineCol(gcss, i);
                out.push_back({std::string(path), ln, col, "GCSS001", GxmlDiagnosticSeverity::error,
                               "Unclosed GCSS comment", {"Add closing '*/'"}});
                return;
            }
            i = end_comment + 2;
            continue;
        }
        if (gcss.substr(i).starts_with("@keyframes") || gcss.substr(i).starts_with("@media")) {
            const auto bo = gcss.find('{', i);
            if (bo == std::string_view::npos) {
                const auto [ln, col] = offsetToLineCol(gcss, i);
                out.push_back({std::string(path), ln, col, "GCSS001", GxmlDiagnosticSeverity::error,
                               "Unclosed @-rule block", {"Add '{ ... }'"}});
                return;
            }
            int depth = 1;
            std::size_t j = bo + 1;
            while (j < gcss.size() && depth > 0) {
                if (gcss[j] == '{') ++depth;
                else if (gcss[j] == '}') --depth;
                ++j;
            }
            if (depth != 0) {
                const auto [ln, col] = offsetToLineCol(gcss, bo);
                out.push_back({std::string(path), ln, col, "GCSS001", GxmlDiagnosticSeverity::error,
                               "Missing closing '}' in @-rule block", {"Add closing '}'"}});
                return;
            }
            i = j;
            continue;
        }

        const auto bo = gcss.find('{', i);
        const auto bc = gcss.find('}', bo == std::string_view::npos ? gcss.size() : bo);
        if (bo == std::string_view::npos || bc == std::string_view::npos) {
            const auto [ln, col] = offsetToLineCol(gcss, i);
            out.push_back({std::string(path), ln, col, "GCSS001", GxmlDiagnosticSeverity::error,
                           "Unclosed GCSS rule block", {"Add matching '{' and '}'"}});
            return;
        }
        const std::string_view decls = trimView(gcss.substr(bo + 1, bc - bo - 1));
        if (decls.empty()) {
            const auto [ln, col] = offsetToLineCol(gcss, i);
            out.push_back({std::string(path), ln, col, "GCSS101", GxmlDiagnosticSeverity::warning,
                           "Empty GCSS rule block", {"Add style declarations or remove empty rule"}});
        } else {
            std::size_t p = 0;
            while (p < decls.size()) {
                const auto semi = decls.find(';', p);
                const auto decl = trimView(decls.substr(p, semi == std::string_view::npos ? decls.size() - p : semi - p));
                const std::size_t abs_off = bo + 1 + p;
                p = (semi == std::string_view::npos) ? decls.size() : semi + 1;
                if (decl.empty()) continue;
                const auto colon = decl.find(':');
                if (colon == std::string_view::npos) continue;
                const std::string prop_name(trimView(decl.substr(0, colon)));
                if (!prop_name.starts_with("--") && !known_set.contains(prop_name)) {
                    const auto [ln, col] = offsetToLineCol(gcss, abs_off);
                    out.push_back({std::string(path), ln, col, "GCSS003", GxmlDiagnosticSeverity::error,
                                   "Unknown GCSS property '" + prop_name + "'",
                                   {"Check standard GCSS properties in GxmlToolingMetadata"}});
                }
            }
        }
        i = bc + 1;
    }
}

} // namespace

bool GxmlDiagnosticReport::hasErrors() const noexcept {
    return errorCount() > 0;
}

std::size_t GxmlDiagnosticReport::errorCount() const noexcept {
    std::size_t n = 0;
    for (const auto& d : diagnostics) {
        if (d.severity == GxmlDiagnosticSeverity::error) ++n;
    }
    return n;
}

std::size_t GxmlDiagnosticReport::warningCount() const noexcept {
    std::size_t n = 0;
    for (const auto& d : diagnostics) {
        if (d.severity == GxmlDiagnosticSeverity::warning) ++n;
    }
    return n;
}

std::string GxmlDiagnosticReport::toCompilerText() const {
    std::ostringstream oss;
    for (const auto& d : diagnostics) {
        const char* sev = (d.severity == GxmlDiagnosticSeverity::error)
            ? "error"
            : (d.severity == GxmlDiagnosticSeverity::warning ? "warning" : "info");
        oss << d.file_path << ":" << d.line << ":" << d.column << ": "
            << sev << " [" << d.code << "]: " << d.message;
        if (!d.fix_suggestions.empty()) {
            oss << " (suggestion: " << d.fix_suggestions.front() << ")";
        }
        oss << "\n";
    }
    return oss.str();
}

std::string GxmlDiagnosticReport::toLspDiagnosticsJson() const {
    std::ostringstream oss;
    oss << "[";
    for (std::size_t i = 0; i < diagnostics.size(); ++i) {
        const auto& d = diagnostics[i];
        if (i > 0) oss << ",";
        const std::uint32_t lsp_line = d.line > 0 ? (d.line - 1u) : 0u;
        const std::uint32_t lsp_col = d.column > 0 ? (d.column - 1u) : 0u;
        // LSP Severity: 1=Error, 2=Warning, 3=Information.
        const int lsp_sev = (d.severity == GxmlDiagnosticSeverity::error)
            ? 1
            : (d.severity == GxmlDiagnosticSeverity::warning ? 2 : 3);
        oss << "{\"file\":\"" << jsonEscape(d.file_path) << "\","
            << "\"range\":{\"start\":{\"line\":" << lsp_line << ",\"character\":" << lsp_col << "},"
            << "\"end\":{\"line\":" << lsp_line << ",\"character\":" << (lsp_col + 1u) << "}},"
            << "\"severity\":" << lsp_sev << ","
            << "\"code\":\"" << jsonEscape(d.code) << "\","
            << "\"message\":\"" << jsonEscape(d.message) << "\","
            << "\"suggestions\":[";
        for (std::size_t s = 0; s < d.fix_suggestions.size(); ++s) {
            if (s > 0) oss << ",";
            oss << "\"" << jsonEscape(d.fix_suggestions[s]) << "\"";
        }
        oss << "]}";
    }
    oss << "]";
    return oss.str();
}

GxmlDiagnosticReport analyzeGxmlGcssWithDiagnostics(
    std::string_view gxml_path,
    std::string_view gxml_text,
    std::string_view gcss_path,
    std::string_view gcss_text) {

    GxmlDiagnosticReport report;
    diagnoseGxml(gxml_path, gxml_text, report.diagnostics);
    diagnoseGcss(gcss_path, gcss_text, report.diagnostics);

    auto parsed = parseGxmlGcssRuntime(gxml_text, gcss_text);
    if (parsed) {
        // 순환 CSS 변수 사전 검사(GCSS004).
        std::unordered_map<std::string, std::string> root_vars;
        for (const auto& r : parsed->rules) {
            if (r.pseudo == GcssPseudoState::root) {
                for (const auto& [k, v] : r.custom_properties) root_vars[k] = v;
            }
        }
        const ThemeProfile default_theme{};
        for (const auto& [k, v] : root_vars) {
            auto chk = resolveGcssVariableExpr("var(" + k + ")", root_vars, default_theme);
            if (!chk && chk.error() == ErrorCode::evaluation_failed) {
                report.diagnostics.push_back({
                    std::string(gcss_path), 1, 1, "GCSS004", GxmlDiagnosticSeverity::error,
                    "Circular CSS variable reference detected for '" + k + "'",
                    {"Break the var() cycle for '" + k + "'"},
                });
            }
        }
        if (!report.hasErrors()) {
            report.package = std::move(*parsed);
        }
    } else if (!report.hasErrors()) {
        report.diagnostics.push_back({
            std::string(gxml_path), 1, 1, "GXML000", GxmlDiagnosticSeverity::error,
            "GXML/GCSS syntax or semantic error",
            {"Verify tag nesting, XML entities, and GCSS syntax"},
        });
    }
    return report;
}

const std::vector<std::string>& GxmlToolingMetadata::standardControlTags() {
    static const std::vector<std::string> kTags = {
        "Window", "Panel", "StackPanel", "Grid", "WrapPanel", "FlexPanel", "DockPanel", "ScrollView",
        "Button", "ToggleButton", "RepeatButton", "CheckBox", "RadioButton", "TextBox", "PasswordBox",
        "NumericUpDown", "Slider", "RangeSlider", "ProgressBar", "Spinner", "Separator", "Image",
        "Icon", "Hyperlink", "Expander", "ComboBox", "ListBox", "TreeView", "DataGrid", "PropertyGrid",
        "TabControl", "DatePicker", "TimePicker", "Calendar", "ColorPicker", "FontPicker", "SearchBox",
        "Breadcrumb", "MenuBar", "ContextMenu", "ToolBar", "StatusBar", "Ribbon", "CommandPalette",
        "Tooltip", "Popup", "Flyout", "Toast", "NotificationPanel", "Drawer", "Accordion", "Wizard",
        "DockingPanel", "CodeEditor", "RichTextEditor", "ImageViewer", "TableEditor", "PlotView", "GraphView",
    };
    return kTags;
}

const std::vector<std::string>& GxmlToolingMetadata::standardGcssProperties() {
    static const std::vector<std::string> kProps = {
        "color", "background", "background-color", "opacity", "material", "animation",
        "width", "height", "min-width", "max-width", "min-height", "max-height",
        "margin", "padding", "gap", "flex-grow",
        "font-family", "font-size", "font-weight",
        "border-color", "border-width", "border-radius",
        "background-gradient", "box-shadow", "elevation", "transform",
        "blur-radius", "tint-opacity", "transition",
    };
    return kProps;
}

const std::vector<std::string>& GxmlToolingMetadata::standardPseudoClasses() {
    static const std::vector<std::string> kPseudos = {
        "hover", "active", "focus", "disabled", "checked", "selected",
        "first-child", "last-child", "focus-visible", "error", "root",
    };
    return kPseudos;
}

const std::vector<std::string>& GxmlToolingMetadata::standardThemeTokens() {
    static const std::vector<std::string> kTokens = {
        "accent", "primary", "surface", "surface_elevated", "background",
        "text_primary", "text_secondary", "border", "error", "warning", "success",
    };
    return kTokens;
}

std::string GxmlToolingMetadata::exportMetadataJson() {
    auto writeArr = [](std::ostringstream& oss, const std::vector<std::string>& items) {
        oss << "[";
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (i > 0) oss << ",";
            oss << "\"" << jsonEscape(items[i]) << "\"";
        }
        oss << "]";
    };
    std::ostringstream oss;
    oss << "{\"control_tags\":";
    writeArr(oss, standardControlTags());
    oss << ",\"gcss_properties\":";
    writeArr(oss, standardGcssProperties());
    oss << ",\"pseudo_classes\":";
    writeArr(oss, standardPseudoClasses());
    oss << ",\"theme_tokens\":";
    writeArr(oss, standardThemeTokens());
    oss << "}";
    return oss.str();
}

} // namespace graphics_ui::core
