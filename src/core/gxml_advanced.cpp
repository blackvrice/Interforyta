#include <graphics-ui/core/gxml_advanced.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstring>

namespace graphics_ui::core {
namespace {

constexpr std::array<std::byte, 8> kAotMagic = {
    std::byte{'G'}, std::byte{'U'}, std::byte{'I'}, std::byte{'A'},
    std::byte{1},   std::byte{0},   std::byte{0},   std::byte{0},
};
constexpr std::size_t kMaxAotBytes = 4 * 1024 * 1024;
constexpr std::uint32_t kMaxCount = 8192;
constexpr std::uint32_t kMaxStringLen = 4096;

std::string_view trim(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
    return sv;
}

std::optional<RenderColor> parseHexColor(std::string_view s) noexcept {
    s = trim(s);
    if (s.size() != 7 || s[0] != '#') return std::nullopt;
    auto hexByte = [](char hi, char lo) -> std::optional<std::uint8_t> {
        auto val = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
            if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
            return -1;
        };
        const int a = val(hi), b = val(lo);
        if (a < 0 || b < 0) return std::nullopt;
        return static_cast<std::uint8_t>((a << 4) | b);
    };
    const auto r = hexByte(s[1], s[2]);
    const auto g = hexByte(s[3], s[4]);
    const auto b = hexByte(s[5], s[6]);
    if (!r || !g || !b) return std::nullopt;
    return RenderColor{*r, *g, *b, 255};
}

std::optional<double> parseDouble(std::string_view s) noexcept {
    s = trim(s);
    if (s.empty()) return std::nullopt;
    if (s.ends_with("px")) s.remove_suffix(2);
    if (s.ends_with("%")) s.remove_suffix(1);
    double out = 0.0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
    if (ec != std::errc{} || ptr != s.data() + s.size() || !std::isfinite(out)) return std::nullopt;
    return out;
}

std::optional<GcssPseudoState> parsePseudo(std::string_view s) noexcept {
    if (s == "hover") return GcssPseudoState::hover;
    if (s == "active") return GcssPseudoState::active;
    if (s == "focus") return GcssPseudoState::focus;
    if (s == "disabled") return GcssPseudoState::disabled;
    if (s == "checked") return GcssPseudoState::checked;
    if (s == "selected") return GcssPseudoState::selected;
    if (s == "first-child") return GcssPseudoState::first_child;
    if (s == "last-child") return GcssPseudoState::last_child;
    return std::nullopt;
}

std::optional<MaterialKind> parseMaterialKind(std::string_view s) noexcept {
    s = trim(s);
    if (s.starts_with("material(") && s.ends_with(")")) {
        s.remove_prefix(9);
        s.remove_suffix(1);
        s = trim(s);
    }
    if (s == "none" || s == "solid") return MaterialKind::solid;
    if (s == "acrylic" || s == "acrylic_inspired") return MaterialKind::acrylic_inspired;
    if (s == "mica" || s == "mica_inspired") return MaterialKind::mica_inspired;
    if (s == "frosted" || s == "frosted_glass" || s == "glass") return MaterialKind::frosted_glass;
    if (s == "aero" || s == "aero_glass") return MaterialKind::aero_glass;
    if (s == "glossy") return MaterialKind::glossy;
    return std::nullopt;
}

std::uint64_t fnv1a64(std::span<const std::byte> data) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    for (const auto b : data) {
        h ^= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(b));
        h *= 1099511628211ULL;
    }
    return h;
}

// 바이너리 직렬화/역직렬화 헬퍼.
struct Writer {
    std::vector<std::byte> buf;

    template <typename T>
    void pod(const T& v) {
        const auto* p = reinterpret_cast<const std::byte*>(&v);
        buf.insert(buf.end(), p, p + sizeof(T));
    }

    void str(std::string_view s) {
        const auto len = static_cast<std::uint32_t>(s.size());
        pod(len);
        const auto* p = reinterpret_cast<const std::byte*>(s.data());
        buf.insert(buf.end(), p, p + len);
    }
};

struct Reader {
    std::span<const std::byte> data;
    std::size_t pos{0};

    template <typename T>
    bool pod(T& out) noexcept {
        if (pos + sizeof(T) > data.size()) return false;
        std::memcpy(&out, data.data() + pos, sizeof(T));
        pos += sizeof(T);
        return true;
    }

    bool str(std::string& out) {
        std::uint32_t len = 0;
        if (!pod(len) || len > kMaxStringLen || pos + len > data.size()) return false;
        out.assign(reinterpret_cast<const char*>(data.data() + pos), len);
        pos += len;
        return true;
    }
};

Result<std::vector<GxmlTemplateNode>> parseGxmlNodes(std::string_view gxml) {
    std::vector<GxmlTemplateNode> nodes;
    std::size_t i = 0;
    while (i < gxml.size()) {
        while (i < gxml.size() && std::isspace(static_cast<unsigned char>(gxml[i]))) ++i;
        if (i >= gxml.size()) break;
        if (gxml[i] != '<') return std::unexpected(ErrorCode::invalid_argument);
        ++i;
        if (i < gxml.size() && gxml[i] == '/') {
            // 닫는 태그(</Tag>) 건너뛰기.
            const auto close = gxml.find('>', i);
            if (close == std::string_view::npos) return std::unexpected(ErrorCode::invalid_argument);
            i = close + 1;
            continue;
        }
        const auto close = gxml.find('>', i);
        if (close == std::string_view::npos) return std::unexpected(ErrorCode::invalid_argument);
        std::string_view inside = trim(gxml.substr(i, close - i));
        if (inside.ends_with("/")) {
            inside.remove_suffix(1);
            inside = trim(inside);
        }
        if (inside.empty()) return std::unexpected(ErrorCode::invalid_argument);

        std::size_t sp = 0;
        while (sp < inside.size() && !std::isspace(static_cast<unsigned char>(inside[sp]))) ++sp;
        GxmlTemplateNode node;
        node.tag = std::string(inside.substr(0, sp));
        std::size_t p = sp;
        while (p < inside.size()) {
            while (p < inside.size() && std::isspace(static_cast<unsigned char>(inside[p]))) ++p;
            if (p >= inside.size()) break;
            const auto eq = inside.find('=', p);
            if (eq == std::string_view::npos) return std::unexpected(ErrorCode::invalid_argument);
            const auto key = trim(inside.substr(p, eq - p));
            p = eq + 1;
            while (p < inside.size() && std::isspace(static_cast<unsigned char>(inside[p]))) ++p;
            if (p >= inside.size() || inside[p] != '"') return std::unexpected(ErrorCode::invalid_argument);
            ++p;
            const auto end_q = inside.find('"', p);
            if (end_q == std::string_view::npos) return std::unexpected(ErrorCode::invalid_argument);
            const auto val = inside.substr(p, end_q - p);
            p = end_q + 1;

            if (key == "id") node.id = std::string(val);
            else if (key == "class") node.class_name = std::string(val);
            else if (key == "g:if") node.condition_expr = std::string(val);
            else if (key == "g:for") node.repeat_source = std::string(val);
            else if (key == "theme") node.theme_resource_ref = std::string(val);
            else if (key == "text") node.text_template = std::string(val);
        }
        if (node.id.empty()) node.id = node.tag + "_" + std::to_string(nodes.size());
        nodes.push_back(std::move(node));
        i = close + 1;
    }
    return nodes;
}

Result<void> parseGcss(std::string_view gcss,
                       std::vector<GcssAdvancedRule>& out_rules,
                       std::vector<GcssKeyframes>& out_keyframes) {
    std::size_t i = 0;
    std::uint32_t order = 0;
    while (i < gcss.size()) {
        while (i < gcss.size() && std::isspace(static_cast<unsigned char>(gcss[i]))) ++i;
        if (i >= gcss.size()) break;

        if (gcss.substr(i).starts_with("@keyframes")) {
            i += 10;
            const auto brace_open = gcss.find('{', i);
            if (brace_open == std::string_view::npos) return std::unexpected(ErrorCode::invalid_argument);
            const auto kf_name = trim(gcss.substr(i, brace_open - i));
            if (kf_name.empty()) return std::unexpected(ErrorCode::invalid_argument);
            i = brace_open + 1;
            // 중첩 중괄호 끝 찾기.
            int depth = 1;
            std::size_t j = i;
            while (j < gcss.size() && depth > 0) {
                if (gcss[j] == '{') ++depth;
                else if (gcss[j] == '}') --depth;
                ++j;
            }
            if (depth != 0) return std::unexpected(ErrorCode::invalid_argument);
            const std::string_view body = gcss.substr(i, j - i - 1);
            i = j;

            GcssKeyframes kf;
            kf.name = std::string(kf_name);
            std::size_t k = 0;
            while (k < body.size()) {
                while (k < body.size() && std::isspace(static_cast<unsigned char>(body[k]))) ++k;
                if (k >= body.size()) break;
                const auto sb = body.find('{', k);
                const auto eb = body.find('}', sb == std::string_view::npos ? body.size() : sb);
                if (sb == std::string_view::npos || eb == std::string_view::npos) {
                    return std::unexpected(ErrorCode::invalid_argument);
                }
                const auto pct = parseDouble(body.substr(k, sb - k));
                if (!pct) return std::unexpected(ErrorCode::invalid_argument);
                GcssKeyframeStep step;
                step.offset = std::clamp(*pct / 100.0, 0.0, 1.0);
                std::string_view props = body.substr(sb + 1, eb - sb - 1);
                std::size_t p = 0;
                while (p < props.size()) {
                    const auto semi = props.find(';', p);
                    const auto decl = trim(props.substr(p, semi == std::string_view::npos ? props.size() - p : semi - p));
                    p = (semi == std::string_view::npos) ? props.size() : semi + 1;
                    if (decl.empty()) continue;
                    const auto colon = decl.find(':');
                    if (colon == std::string_view::npos) return std::unexpected(ErrorCode::invalid_argument);
                    const auto pk = trim(decl.substr(0, colon));
                    const auto pv = parseDouble(decl.substr(colon + 1));
                    if (!pv) return std::unexpected(ErrorCode::invalid_argument);
                    if (pk == "opacity") step.opacity = *pv;
                    else if (pk == "translate-x") step.translate_x = *pv;
                    else if (pk == "translate-y") step.translate_y = *pv;
                    else if (pk == "scale") step.scale = *pv;
                }
                kf.steps.push_back(step);
                k = eb + 1;
            }
            if (kf.steps.empty()) return std::unexpected(ErrorCode::invalid_argument);
            std::ranges::sort(kf.steps, {}, &GcssKeyframeStep::offset);
            out_keyframes.push_back(std::move(kf));
            continue;
        }

        const auto brace_open = gcss.find('{', i);
        const auto brace_close = gcss.find('}', brace_open == std::string_view::npos ? gcss.size() : brace_open);
        if (brace_open == std::string_view::npos || brace_close == std::string_view::npos) {
            return std::unexpected(ErrorCode::invalid_argument);
        }
        const auto selector = trim(gcss.substr(i, brace_open - i));
        const auto decls = gcss.substr(brace_open + 1, brace_close - brace_open - 1);
        i = brace_close + 1;
        if (selector.empty()) return std::unexpected(ErrorCode::invalid_argument);

        GcssAdvancedRule rule;
        rule.source_order = order++;
        // 선택자 분해: Tag#id.class:pseudo
        std::size_t s = 0;
        while (s < selector.size()) {
            const char c = selector[s];
            if (c == '#' || c == '.' || c == ':') {
                ++s;
                std::size_t e = s;
                while (e < selector.size() && selector[e] != '#' && selector[e] != '.' && selector[e] != ':') ++e;
                const auto tok = selector.substr(s, e - s);
                if (tok.empty()) return std::unexpected(ErrorCode::invalid_argument);
                if (c == '#') {
                    rule.id = std::string(tok);
                    ++rule.specificity.id_weight;
                } else if (c == '.') {
                    rule.class_name = std::string(tok);
                    ++rule.specificity.class_weight;
                } else {
                    const auto ps = parsePseudo(tok);
                    if (!ps) return std::unexpected(ErrorCode::invalid_argument);
                    rule.pseudo = *ps;
                    ++rule.specificity.class_weight;
                }
                s = e;
            } else {
                std::size_t e = s;
                while (e < selector.size() && selector[e] != '#' && selector[e] != '.' && selector[e] != ':') ++e;
                rule.tag = std::string(selector.substr(s, e - s));
                ++rule.specificity.type_weight;
                s = e;
            }
        }

        std::size_t p = 0;
        while (p < decls.size()) {
            const auto semi = decls.find(';', p);
            const auto decl = trim(decls.substr(p, semi == std::string_view::npos ? decls.size() - p : semi - p));
            p = (semi == std::string_view::npos) ? decls.size() : semi + 1;
            if (decl.empty()) continue;
            const auto colon = decl.find(':');
            if (colon == std::string_view::npos) return std::unexpected(ErrorCode::invalid_argument);
            const auto pk = trim(decl.substr(0, colon));
            const auto pv = trim(decl.substr(colon + 1));
            if (pk == "color") {
                const auto c = parseHexColor(pv);
                if (!c) return std::unexpected(ErrorCode::invalid_argument);
                rule.color = *c;
            } else if (pk == "background" || pk == "background-color") {
                const auto c = parseHexColor(pv);
                if (!c) return std::unexpected(ErrorCode::invalid_argument);
                rule.background = *c;
            } else if (pk == "opacity") {
                const auto d = parseDouble(pv);
                if (!d || *d < 0.0 || *d > 1.0) return std::unexpected(ErrorCode::invalid_argument);
                rule.opacity = *d;
            } else if (pk == "material") {
                const auto m = parseMaterialKind(pv);
                if (!m) return std::unexpected(ErrorCode::invalid_argument);
                rule.material_ref = *m;
            } else if (pk == "animation") {
                rule.animation_name = std::string(pv);
            } else {
                return std::unexpected(ErrorCode::invalid_argument);
            }
        }
        out_rules.push_back(std::move(rule));
    }
    return {};
}

} // namespace

// ---------------------------------------------------------------------------
// GxmlBindingEngine
// ---------------------------------------------------------------------------

Result<void> GxmlBindingEngine::registerConverter(GxmlValueConverter converter) {
    if (converter.id.empty() || !converter.to_ui || !converter.from_ui) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    converters_[converter.id] = std::move(converter);
    return {};
}

Result<void> GxmlBindingEngine::registerValidator(GxmlValidationRule rule) {
    if (rule.id.empty() || !rule.validate) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    validators_[rule.id] = std::move(rule);
    return {};
}

Result<void> GxmlBindingEngine::bind(GxmlBindingSpec spec) {
    if (spec.node_id.empty() || spec.field_name.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    if (!spec.converter_id.empty() && !converters_.contains(spec.converter_id)) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    if (!spec.validator_id.empty() && !validators_.contains(spec.validator_id)) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    bindings_[spec.node_id] = std::move(spec);
    return {};
}

Result<StateValue> GxmlBindingEngine::pullToUi(std::string_view node_id, const StateValue& model_value) const {
    const auto it = bindings_.find(std::string(node_id));
    if (it == bindings_.end()) return std::unexpected(ErrorCode::stale_handle);
    if (!it->second.converter_id.empty()) {
        return converters_.at(it->second.converter_id).to_ui(model_value);
    }
    return model_value;
}

Result<StateValue> GxmlBindingEngine::pushFromUi(std::string_view node_id, const StateValue& ui_value) {
    const std::string key(node_id);
    const auto it = bindings_.find(key);
    if (it == bindings_.end()) return std::unexpected(ErrorCode::stale_handle);
    if (it->second.mode != BindingMode::two_way) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    StateValue converted = ui_value;
    if (!it->second.converter_id.empty()) {
        auto conv = converters_.at(it->second.converter_id).from_ui(ui_value);
        if (!conv) {
            last_errors_[key] = "Value conversion failed";
            return std::unexpected(conv.error());
        }
        converted = std::move(conv.value());
    }
    if (!it->second.validator_id.empty()) {
        const auto& rule = validators_.at(it->second.validator_id);
        if (auto vr = rule.validate(converted); !vr) {
            last_errors_[key] = rule.message.empty() ? "Validation failed" : rule.message;
            return std::unexpected(vr.error());
        }
    }
    last_errors_.erase(key);
    last_valid_[key] = converted;
    return converted;
}

std::string GxmlBindingEngine::lastValidationError(std::string_view node_id) const {
    if (const auto it = last_errors_.find(std::string(node_id)); it != last_errors_.end()) {
        return it->second;
    }
    return {};
}

// ---------------------------------------------------------------------------
// Runtime Parse & Binary AOT Compiler/Loader
// ---------------------------------------------------------------------------

Result<CompiledGxmlPackage> parseGxmlGcssRuntime(std::string_view gxml_text, std::string_view gcss_text) {
    auto nodes = parseGxmlNodes(gxml_text);
    if (!nodes) return std::unexpected(nodes.error());

    CompiledGxmlPackage pkg;
    pkg.version = 1;
    pkg.nodes = std::move(nodes.value());
    if (auto css_res = parseGcss(gcss_text, pkg.rules, pkg.keyframes); !css_res) {
        return std::unexpected(css_res.error());
    }
    return pkg;
}

Result<std::vector<std::byte>> compileGxmlGcssToAot(std::string_view gxml_text, std::string_view gcss_text) {
    auto pkg_res = parseGxmlGcssRuntime(gxml_text, gcss_text);
    if (!pkg_res) return std::unexpected(pkg_res.error());
    const auto& pkg = pkg_res.value();

    Writer w;
    w.buf.insert(w.buf.end(), kAotMagic.begin(), kAotMagic.end());
    w.pod(pkg.version);

    w.pod(static_cast<std::uint32_t>(pkg.nodes.size()));
    for (const auto& n : pkg.nodes) {
        w.str(n.id);
        w.str(n.tag);
        w.str(n.class_name);
        w.str(n.condition_expr);
        w.str(n.repeat_source);
        w.str(n.theme_resource_ref);
        w.str(n.text_template);
    }

    w.pod(static_cast<std::uint32_t>(pkg.rules.size()));
    for (const auto& r : pkg.rules) {
        w.str(r.tag);
        w.str(r.id);
        w.str(r.class_name);
        w.pod(r.pseudo);
        w.pod(r.specificity);
        w.pod(r.source_order);
        const std::uint8_t flags =
            (r.color ? 1u : 0u) | (r.background ? 2u : 0u) | (r.opacity ? 4u : 0u) | (r.material_ref ? 8u : 0u);
        w.pod(flags);
        if (r.color) w.pod(*r.color);
        if (r.background) w.pod(*r.background);
        if (r.opacity) w.pod(*r.opacity);
        if (r.material_ref) w.pod(*r.material_ref);
        w.str(r.animation_name);
    }

    w.pod(static_cast<std::uint32_t>(pkg.keyframes.size()));
    for (const auto& kf : pkg.keyframes) {
        w.str(kf.name);
        w.pod(static_cast<std::uint32_t>(kf.steps.size()));
        for (const auto& st : kf.steps) {
            w.pod(st);
        }
    }

    const std::uint64_t checksum = fnv1a64(w.buf);
    w.pod(checksum);
    return std::move(w.buf);
}

Result<CompiledGxmlPackage> loadGxmlGcssFromAot(std::span<const std::byte> aot_bytes) {
    if (aot_bytes.size() < kAotMagic.size() + sizeof(std::uint64_t) + sizeof(std::uint32_t) ||
        aot_bytes.size() > kMaxAotBytes) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    if (!std::equal(kAotMagic.begin(), kAotMagic.end(), aot_bytes.begin())) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    const auto payload = aot_bytes.first(aot_bytes.size() - sizeof(std::uint64_t));
    std::uint64_t stored_checksum = 0;
    std::memcpy(&stored_checksum, aot_bytes.data() + payload.size(), sizeof(std::uint64_t));
    if (stored_checksum != fnv1a64(payload)) {
        return std::unexpected(ErrorCode::invalid_argument);
    }

    Reader r{payload, kAotMagic.size()};
    CompiledGxmlPackage pkg;
    if (!r.pod(pkg.version) || pkg.version != 1) return std::unexpected(ErrorCode::invalid_argument);

    std::uint32_t node_count = 0;
    if (!r.pod(node_count) || node_count > kMaxCount) return std::unexpected(ErrorCode::invalid_argument);
    pkg.nodes.resize(node_count);
    for (auto& n : pkg.nodes) {
        if (!r.str(n.id) || !r.str(n.tag) || !r.str(n.class_name) || !r.str(n.condition_expr) ||
            !r.str(n.repeat_source) || !r.str(n.theme_resource_ref) || !r.str(n.text_template)) {
            return std::unexpected(ErrorCode::invalid_argument);
        }
    }

    std::uint32_t rule_count = 0;
    if (!r.pod(rule_count) || rule_count > kMaxCount) return std::unexpected(ErrorCode::invalid_argument);
    pkg.rules.resize(rule_count);
    for (auto& rule : pkg.rules) {
        std::uint8_t flags = 0;
        if (!r.str(rule.tag) || !r.str(rule.id) || !r.str(rule.class_name) || !r.pod(rule.pseudo) ||
            !r.pod(rule.specificity) || !r.pod(rule.source_order) || !r.pod(flags)) {
            return std::unexpected(ErrorCode::invalid_argument);
        }
        if (flags & 1u) { RenderColor c; if (!r.pod(c)) return std::unexpected(ErrorCode::invalid_argument); rule.color = c; }
        if (flags & 2u) { RenderColor c; if (!r.pod(c)) return std::unexpected(ErrorCode::invalid_argument); rule.background = c; }
        if (flags & 4u) { double d = 0.0; if (!r.pod(d)) return std::unexpected(ErrorCode::invalid_argument); rule.opacity = d; }
        if (flags & 8u) { MaterialKind m; if (!r.pod(m)) return std::unexpected(ErrorCode::invalid_argument); rule.material_ref = m; }
        if (!r.str(rule.animation_name)) return std::unexpected(ErrorCode::invalid_argument);
    }

    std::uint32_t kf_count = 0;
    if (!r.pod(kf_count) || kf_count > kMaxCount) return std::unexpected(ErrorCode::invalid_argument);
    pkg.keyframes.resize(kf_count);
    for (auto& kf : pkg.keyframes) {
        std::uint32_t step_count = 0;
        if (!r.str(kf.name) || !r.pod(step_count) || step_count > kMaxCount) {
            return std::unexpected(ErrorCode::invalid_argument);
        }
        kf.steps.resize(step_count);
        for (auto& st : kf.steps) {
            if (!r.pod(st)) return std::unexpected(ErrorCode::invalid_argument);
        }
    }

    if (r.pos != payload.size()) return std::unexpected(ErrorCode::invalid_argument);
    return pkg;
}

// ---------------------------------------------------------------------------
// Template Evaluation, GCSS Specificity Resolution, Keyframes, Hot Reload
// ---------------------------------------------------------------------------

Result<std::vector<GxmlEvaluatedNode>> evaluateGxmlTemplates(
    const CompiledGxmlPackage& pkg,
    const std::unordered_map<std::string, bool>& bool_flags,
    const std::unordered_map<std::string, std::vector<std::string>>& repeat_lists,
    const ThemeProfile& theme) {

    auto resolveThemeColor = [&](std::string_view ref) -> std::optional<RenderColor> {
        if (ref.empty()) return std::nullopt;
        if (ref == "theme:accent") return theme.colors.accent;
        if (ref == "theme:surface") return theme.colors.surface;
        if (ref == "theme:background") return theme.colors.background;
        if (ref == "theme:text_primary") return theme.colors.text_primary;
        if (ref == "theme:border") return theme.colors.border;
        return std::nullopt;
    };

    auto evalCondition = [&](std::string_view expr) -> bool {
        if (expr.empty()) return true;
        bool negate = false;
        if (expr.starts_with("!")) {
            negate = true;
            expr.remove_prefix(1);
        }
        const auto it = bool_flags.find(std::string(expr));
        const bool val = (it != bool_flags.end()) ? it->second : false;
        return negate ? !val : val;
    };

    std::vector<GxmlEvaluatedNode> out;
    for (const auto& node : pkg.nodes) {
        if (!evalCondition(node.condition_expr)) continue;
        const auto theme_color = resolveThemeColor(node.theme_resource_ref);
        if (!node.repeat_source.empty()) {
            const auto it = repeat_lists.find(node.repeat_source);
            if (it == repeat_lists.end()) continue;
            for (std::size_t idx = 0; idx < it->second.size(); ++idx) {
                std::string text = node.text_template;
                if (const auto pos = text.find("{item}"); pos != std::string::npos) {
                    text.replace(pos, 6, it->second[idx]);
                }
                out.push_back(GxmlEvaluatedNode{
                    node.id + "#" + std::to_string(idx),
                    node.tag,
                    node.class_name,
                    std::move(text),
                    theme_color,
                });
            }
        } else {
            out.push_back(GxmlEvaluatedNode{
                node.id,
                node.tag,
                node.class_name,
                node.text_template,
                theme_color,
            });
        }
    }
    return out;
}

GcssResolvedStyle resolveGcssStyle(
    const CompiledGxmlPackage& pkg,
    std::string_view tag,
    std::string_view id,
    std::string_view class_name,
    GcssPseudoState pseudo,
    const ThemeProfile& theme) {

    GcssResolvedStyle out;
    out.color = theme.colors.text_primary;
    out.background = theme.colors.surface;
    out.material = theme.surface_material.kind;

    std::vector<const GcssAdvancedRule*> matched;
    for (const auto& rule : pkg.rules) {
        if (!rule.tag.empty() && rule.tag != tag) continue;
        if (!rule.id.empty() && rule.id != id) continue;
        if (!rule.class_name.empty() && rule.class_name != class_name) continue;
        if (rule.pseudo != GcssPseudoState::none && rule.pseudo != pseudo) continue;
        matched.push_back(&rule);
    }

    std::ranges::sort(matched, [](const GcssAdvancedRule* a, const GcssAdvancedRule* b) {
        if (a->specificity != b->specificity) return a->specificity < b->specificity;
        return a->source_order < b->source_order;
    });

    for (const auto* r : matched) {
        if (r->color) out.color = *r->color;
        if (r->background) out.background = *r->background;
        if (r->opacity) out.opacity = *r->opacity;
        if (r->material_ref) out.material = *r->material_ref;
        if (!r->animation_name.empty()) out.animation_name = r->animation_name;
    }
    return out;
}

Result<GcssKeyframeStep> sampleGcssKeyframes(
    const CompiledGxmlPackage& pkg,
    std::string_view animation_name,
    double progress) {

    if (!std::isfinite(progress)) return std::unexpected(ErrorCode::invalid_argument);
    const double t = std::clamp(progress, 0.0, 1.0);
    const auto it = std::ranges::find(pkg.keyframes, animation_name, &GcssKeyframes::name);
    if (it == pkg.keyframes.end() || it->steps.empty()) {
        return std::unexpected(ErrorCode::stale_handle);
    }
    const auto& steps = it->steps;
    if (t <= steps.front().offset) return steps.front();
    if (t >= steps.back().offset) return steps.back();

    for (std::size_t i = 0; i + 1 < steps.size(); ++i) {
        const auto& a = steps[i];
        const auto& b = steps[i + 1];
        if (t >= a.offset && t <= b.offset) {
            const double span = b.offset - a.offset;
            const double f = (span > 1e-9) ? (t - a.offset) / span : 0.0;
            return GcssKeyframeStep{
                t,
                a.opacity + (b.opacity - a.opacity) * f,
                a.translate_x + (b.translate_x - a.translate_x) * f,
                a.translate_y + (b.translate_y - a.translate_y) * f,
                a.scale + (b.scale - a.scale) * f,
            };
        }
    }
    return steps.back();
}

Result<void> GxmlHotReloadController::applySource(
    std::uint64_t version, std::string_view gxml_text, std::string_view gcss_text) {
    if (version <= version_) return std::unexpected(ErrorCode::stale_handle);
    auto parsed = parseGxmlGcssRuntime(gxml_text, gcss_text);
    if (!parsed) return std::unexpected(parsed.error());
    active_ = std::move(parsed.value());
    version_ = version;
    return {};
}

Result<void> GxmlHotReloadController::applyAot(std::uint64_t version, std::span<const std::byte> aot_bytes) {
    if (version <= version_) return std::unexpected(ErrorCode::stale_handle);
    auto loaded = loadGxmlGcssFromAot(aot_bytes);
    if (!loaded) return std::unexpected(loaded.error());
    active_ = std::move(loaded.value());
    version_ = version;
    return {};
}

} // namespace graphics_ui::core
