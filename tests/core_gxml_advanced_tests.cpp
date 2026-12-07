// P25-01: GXML/GCSS 언어 확장(Two-Way/ValueConverter/Validation/g:if/g:for/Theme Resource/Pseudo/Specificity/Keyframe/Material)
// 및 바이너리 AOT 사전 컴파일 Parity/성능 벤치마크·Hot Reload 계약 테스트.

#include <graphics-ui/core/gxml_advanced.hpp>
#include <graphics-ui/core/gxml_diagnostics.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/ui_control_runtime.hpp>

#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>

using namespace graphics_ui::core;

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        ++g_failures;
    }
}

} // namespace

int main() {
    auto mgr_res = ThemeManager::create();
    expect(static_cast<bool>(mgr_res), "ThemeManager created");
    if (!mgr_res) return 1;
    auto& mgr = **mgr_res;
    expect(static_cast<bool>(registerAllOfficialThemes(mgr)), "Official themes registered");
    expect(static_cast<bool>(mgr.setTheme("fluent2.dark")), "Set fluent2.dark");
    const ThemeProfile dark_theme = mgr.activeTheme();

    // 1) Two-Way Binding + ValueConverter + Validation 검증.
    GxmlBindingEngine binder;
    expect(static_cast<bool>(binder.registerConverter(GxmlValueConverter{
        "int_to_text",
        [](const StateValue& v) -> Result<StateValue> {
            const auto* n = std::get_if<std::int64_t>(&v);
            if (!n) return std::unexpected(ErrorCode::invalid_argument);
            return StateValue{std::to_string(*n)};
        },
        [](const StateValue& v) -> Result<StateValue> {
            const auto* s = std::get_if<std::string>(&v);
            if (!s) return std::unexpected(ErrorCode::invalid_argument);
            try { return StateValue{static_cast<std::int64_t>(std::stoll(*s))}; }
            catch (...) { return std::unexpected(ErrorCode::invalid_argument); }
        }
    })), "Register ValueConverter");

    expect(static_cast<bool>(binder.registerValidator(GxmlValidationRule{
        "range_0_100",
        [](const StateValue& v) -> Result<void> {
            const auto* n = std::get_if<std::int64_t>(&v);
            if (!n || *n < 0 || *n > 100) return std::unexpected(ErrorCode::invalid_argument);
            return {};
        },
        "Value must be in [0, 100]"
    })), "Register ValidationRule");

    expect(static_cast<bool>(binder.bind({"volume_input", "volume", BindingMode::two_way, "int_to_text", "range_0_100"})),
           "Bind two-way input");
    expect(static_cast<bool>(binder.bind({"readonly_label", "volume", BindingMode::one_way, "int_to_text", ""})),
           "Bind one-way label");

    auto ui_val = binder.pullToUi("volume_input", StateValue{std::int64_t{75}});
    expect(ui_val && std::get<std::string>(*ui_val) == "75", "pullToUi converts int to text");

    auto pushed_ok = binder.pushFromUi("volume_input", StateValue{std::string{"82"}});
    expect(pushed_ok && std::get<std::int64_t>(*pushed_ok) == 82, "pushFromUi converts & validates valid value");

    auto pushed_bad = binder.pushFromUi("volume_input", StateValue{std::string{"250"}});
    expect(!pushed_bad && binder.lastValidationError("volume_input") == "Value must be in [0, 100]",
           "Out-of-range value rejected with validation error");

    auto pushed_oneway = binder.pushFromUi("readonly_label", StateValue{std::string{"10"}});
    expect(!pushed_oneway, "One-way binding rejects pushFromUi");

    // 2) GXML/GCSS 확장 파싱 (Conditional, Repeated, Dynamic Theme Resource, Pseudo, Specificity, Keyframes, Material).
    const std::string gxml = R"(
        <Panel id="root" class="card" theme="theme:surface" text="Main" />
        <TextBlock id="banner" g:if="show_banner" theme="theme:accent" text="Welcome" />
        <TextBlock id="loading" g:if="!is_ready" text="Loading..." />
        <Button id="row" g:for="items" class="primary" theme="theme:accent" text="Item: {item}" />
    )";
    const std::string gcss = R"(
        @keyframes fadeSlide {
            0% { opacity: 0; translate-y: 12; scale: 0.9; }
            100% { opacity: 1; translate-y: 0; scale: 1.0; }
        }
        Button { color: #cccccc; background: #222222; material: material(mica); }
        Button:hover { background: #334455; }
        .primary:hover { background: #446688; material: material(acrylic); animation: fadeSlide; }
        #specialBtn { background: #aa2244; opacity: 0.85; }
    )";

    auto runtime_pkg = parseGxmlGcssRuntime(gxml, gcss);
    expect(static_cast<bool>(runtime_pkg), "Runtime GXML/GCSS parse succeeds");
    if (!runtime_pkg) return 1;

    // 3) Conditional + Repeated + Dynamic Theme Resource 평가.
    const std::unordered_map<std::string, bool> flags = {{"show_banner", true}, {"is_ready", true}};
    const std::unordered_map<std::string, std::vector<std::string>> lists = {{"items", {"Alpha", "Beta", "Gamma"}}};
    auto eval = evaluateGxmlTemplates(*runtime_pkg, flags, lists, dark_theme);
    expect(static_cast<bool>(eval), "evaluateGxmlTemplates succeeds");
    if (eval) {
        // root + banner + 3 repeated rows = 5 (loading is excluded by !is_ready).
        expect(eval->size() == 5, "Conditional excluded !is_ready and repeated expanded 3 items");
        expect(eval->at(1).resolved_theme_color == dark_theme.colors.accent, "Dynamic theme:accent resolved");
        expect(eval->at(2).id == "row#0" && eval->at(2).resolved_text == "Item: Alpha", "Repeated item #0");
        expect(eval->at(4).id == "row#2" && eval->at(4).resolved_text == "Item: Gamma", "Repeated item #2");
    }

    // 4) Specificity, Pseudo-Class, Material Reference, Keyframe 보간 검증.
    const auto hover_style = resolveGcssStyle(*runtime_pkg, "Button", "row#0", "primary", GcssPseudoState::hover, dark_theme);
    expect(hover_style.background == RenderColor{0x44, 0x66, 0x88, 255}, ".primary:hover beats Button:hover");
    expect(hover_style.material == MaterialKind::acrylic_inspired, "GCSS material(acrylic) resolved");
    expect(hover_style.animation_name == "fadeSlide", "GCSS animation reference resolved");

    const auto id_style = resolveGcssStyle(*runtime_pkg, "Button", "specialBtn", "primary", GcssPseudoState::hover, dark_theme);
    expect(id_style.background == RenderColor{0xaa, 0x22, 0x44, 255}, "#specialBtn ID specificity beats .primary:hover");
    expect(std::abs(id_style.opacity - 0.85) < 1e-6, "#specialBtn opacity resolved");

    const auto mid_kf = sampleGcssKeyframes(*runtime_pkg, "fadeSlide", 0.5);
    expect(mid_kf && std::abs(mid_kf->opacity - 0.5) < 1e-6 && std::abs(mid_kf->translate_y - 6.0) < 1e-6 &&
           std::abs(mid_kf->scale - 0.95) < 1e-6, "Keyframe 50% linear interpolation exact");

    // 5) AOT 사전 컴파일 Parity + 변조 차단 + 초기화 성능 실측 벤치마크.
    std::string bench_gxml;
    std::string bench_gcss = gcss;
    for (int i = 0; i < 24; ++i) {
        bench_gxml += "<Button id=\"btn_" + std::to_string(i) + "\" class=\"primary\" theme=\"theme:accent\" text=\"Action " +
                      std::to_string(i) + "\" />\n";
        bench_gcss += "#btn_" + std::to_string(i) + ":hover { background: #335577; material: material(acrylic); }\n";
    }

    auto bench_runtime = parseGxmlGcssRuntime(bench_gxml, bench_gcss);
    auto aot_bytes = compileGxmlGcssToAot(bench_gxml, bench_gcss);
    expect(bench_runtime && aot_bytes && !aot_bytes->empty(), "AOT compile succeeded");
    if (!bench_runtime || !aot_bytes) return 1;

    auto aot_loaded = loadGxmlGcssFromAot(*aot_bytes);
    expect(aot_loaded && *aot_loaded == *bench_runtime, "AOT <-> Runtime exact structural parity");

    // 1바이트 변조 거부 검증.
    auto tampered = *aot_bytes;
    tampered[tampered.size() / 2] ^= std::byte{0x5A};
    expect(!loadGxmlGcssFromAot(tampered), "Tampered AOT rejected by FNV-1a checksum");

    constexpr int kBenchIters = 500;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < kBenchIters; ++i) {
        auto r = parseGxmlGcssRuntime(bench_gxml, bench_gcss);
        if (!r) return 2;
    }
    const auto t1 = std::chrono::steady_clock::now();
    for (int i = 0; i < kBenchIters; ++i) {
        auto r = loadGxmlGcssFromAot(*aot_bytes);
        if (!r) return 2;
    }
    const auto t2 = std::chrono::steady_clock::now();

    const double runtime_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double aot_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
    const double speedup = (aot_ms > 0.0) ? (runtime_ms / aot_ms) : 0.0;
    expect(aot_ms < runtime_ms, "AOT binary load is faster than runtime text parsing");

    // 6) 버전형 트랜잭션 Hot Reload 검증.
    GxmlHotReloadController reload;
    expect(static_cast<bool>(reload.applyAot(1, *aot_bytes)), "Hot Reload v1 via AOT");
    expect(!reload.applyAot(1, *aot_bytes), "Stale version rejected");
    expect(!reload.applySource(2, "<BrokenTag", "Button { bad_prop: 1; }"), "Invalid Hot Reload rejected");
    expect(reload.currentVersion() == 1 && reload.activePackage() == *bench_runtime,
           "Last-good package preserved on Hot Reload failure");
    expect(static_cast<bool>(reload.applySource(2, gxml, gcss)), "Valid Hot Reload v2 applied");
    expect(reload.currentVersion() == 2 && reload.activePackage() == *runtime_pkg, "Hot Reload v2 active");

    // 7) P28-01: 계층 GXML 파서 통합(중첩 트리/닫는 태그 엄격 검증/XML Escaping/주석/Namespace/Import/UserControl/Attached Property/g:if 서브트리 스킵/UiControlHost 1:1 마운트).
    {
        // 7-a) 잘못된 GXML 엄격 거부 검증.
        expect(!parseGxmlGcssRuntime("<Panel><Button></Panel>", ""), "Mismatched closing tag rejected");
        expect(!parseGxmlGcssRuntime("<Panel><Button/>", ""), "Unclosed tag rejected");
        expect(!parseGxmlGcssRuntime("</Panel>", ""), "Orphan closing tag rejected");
        expect(!parseGxmlGcssRuntime("<Panel id=\"a\" id=\"b\"/>", ""), "Duplicate attribute rejected");
        expect(!parseGxmlGcssRuntime("<Panel text=\"a &unknown; b\"/>", ""), "Unknown XML entity rejected");
        expect(!parseGxmlGcssRuntime("<!-- unclosed comment <Panel/>", ""), "Unclosed XML comment rejected");

        // 7-b) 중첩 계층 + XML 선언/주석 + Entity Escaping + Namespace + Import + UserControl + Attached Property + g:if/g:for.
        const std::string hier_gxml = R"gxml(<?xml version="1.0" encoding="UTF-8"?>
<!-- P28-01 hierarchical document -->
<Import src="themes/fluent2.gcss"/>
<UserControl name="StatusCard">
  <Panel id="card_box" width="220" height="44">
    <Button id="card_btn" text="Card: {item}"/>
  </Panel>
</UserControl>
<ui:Panel id="root" xmlns="urn:graphics-ui" xmlns:ui="urn:graphics-ui:controls" orientation="vertical">
  <Panel id="toolbar" orientation="horizontal" width="460" height="48">
    <Button id="save_btn" Grid.Row="0" Grid.Column="1">Save &amp; &lt;Export&gt; &#65;</Button>
    <StatusCard id="status1" g:for="cards"/>
  </Panel>
  <Panel id="hidden_branch" g:if="show_secret">
    <Button id="secret_child" text="Should be skipped"/>
  </Panel>
</ui:Panel>
)gxml";

        auto h_pkg = parseGxmlGcssRuntime(hier_gxml, "");
        expect(static_cast<bool>(h_pkg), "Hierarchical GXML parses cleanly");
        if (h_pkg) {
            expect(h_pkg->namespaces.size() == 2u && h_pkg->namespaces.at("ui") == "urn:graphics-ui:controls",
                   "Namespaces parsed");
            expect(h_pkg->imports.size() == 1u && h_pkg->imports[0] == "themes/fluent2.gcss", "Imports parsed");
            expect(h_pkg->user_controls.contains("StatusCard") && h_pkg->user_controls.at("StatusCard").size() == 2u,
                   "UserControl definition parsed");
            // AST 계층 parent_index 검증: root(0) -> toolbar(1) -> save_btn(2).
            expect(h_pkg->nodes.size() >= 6u && !h_pkg->nodes[0].parent_index.has_value() &&
                   h_pkg->nodes[0].namespace_prefix == "ui" &&
                   h_pkg->nodes[1].parent_index == std::optional<std::uint32_t>{0u} &&
                   h_pkg->nodes[2].parent_index == std::optional<std::uint32_t>{1u},
                   "Nested AST parent_index accurate");
            expect(h_pkg->nodes[2].text_template == "Save & <Export> A", "XML entity unescaping in text content");
            expect(h_pkg->nodes[2].attributes.at("Grid.Row") == "0" &&
                   h_pkg->nodes[2].attributes.at("Grid.Column") == "1",
                   "Attached properties preserved");

            // AOT 왕복 무손실 일치 검증.
            auto h_aot = compileGxmlGcssToAot(hier_gxml, "");
            expect(static_cast<bool>(h_aot), "Hierarchical GXML AOT compile succeeds");
            if (h_aot) {
                auto h_loaded = loadGxmlGcssFromAot(*h_aot);
                expect(static_cast<bool>(h_loaded) && *h_loaded == *h_pkg,
                       "Hierarchical AOT roundtrip exact parity");
            }

            // g:if false 부모 서브트리 스킵 + UserControl g:for 확장 + parent_id 검증.
            const auto eval_res = evaluateGxmlTemplates(
                *h_pkg,
                {{"show_secret", false}},
                {{"cards", {"CPU", "GPU"}}},
                ThemeProfile{});
            expect(static_cast<bool>(eval_res), "Hierarchical evaluateGxmlTemplates succeeds");
            if (eval_res) {
                bool found_secret = false;
                bool found_gpu_card = false;
                std::string save_btn_parent;
                for (const auto& en : *eval_res) {
                    if (en.id == "hidden_branch" || en.id == "secret_child") found_secret = true;
                    if (en.id == "save_btn") save_btn_parent = en.parent_id;
                    if (en.resolved_text == "Card: GPU") found_gpu_card = true;
                }
                expect(!found_secret, "Parent g:if=false skips entire child subtree");
                expect(save_btn_parent == "toolbar", "Nested child parent_id matches toolbar");
                expect(found_gpu_card, "UserControl instantiated inside g:for with {item} substitution");
            }

            // UiControlHost::mountGxmlPackage 1:1 계층 마운트 + 레이아웃 검증.
            auto tm = ThemeManager::create();
            auto tr = ControlTemplateRegistry::create();
            if (tm && tr) {
                std::shared_ptr<ThemeManager> tm_s = std::move(*tm);
                std::shared_ptr<ControlTemplateRegistry> tr_s = std::move(*tr);
                (void)registerAllOfficialThemes(*tm_s);
                (void)tm_s->setTheme("fluent2.dark");
                auto host_res = UiControlHost::create(tm_s, tr_s);
                expect(static_cast<bool>(host_res), "UiControlHost created for GXML hierarchy mount");
                if (host_res) {
                    auto mounted = (*host_res)->mountGxmlPackage(*h_pkg, {{"show_secret", false}}, {{"cards", {"CPU", "GPU"}}});
                    expect(static_cast<bool>(mounted) && *mounted == 7u, "Mounted 7 hierarchical runtime elements (root+toolbar+save_btn+2x2 UserControl)");
                    auto laid = (*host_res)->layout(LayoutSize{800.0, 600.0});
                    expect(static_cast<bool>(laid), "Hierarchical mounted GXML layouts cleanly");
                    expect((*host_res)->elementBounds("save_btn").has_value() &&
                           !(*host_res)->elementBounds("secret_child").has_value(),
                           "Mounted runtime tree matches evaluated hierarchical AST 1:1");
                }
            }
        }
    }

    // 8) P28-03: GCSS 선택자 확장 통합(Type/Class/ID/Attribute 5종/Combinator 4종/10종 Pseudo/Template Part/선택자 그룹/부정 선택자 거부/AOT 왕복).
    {
        // 부정 선택자 엄격 거부.
        expect(!parseGxmlGcssRuntime("<Panel/>", "Panel > { color: #ffffff; }"), "Trailing combinator rejected");
        expect(!parseGxmlGcssRuntime("<Panel/>", "Panel > > Button { color: #ffffff; }"), "Double combinator rejected");
        expect(!parseGxmlGcssRuntime("<Panel/>", "Button:unknown-pseudo { color: #ffffff; }"), "Unknown pseudo rejected");
        expect(!parseGxmlGcssRuntime("<Panel/>", "Button[unclosed { color: #ffffff; }"), "Unclosed attribute selector rejected");
        expect(!parseGxmlGcssRuntime("<Panel/>", "Button::part() { color: #ffffff; }"), "Empty template part rejected");
        expect(!parseGxmlGcssRuntime("<Panel/>", "Button, { color: #ffffff; }"), "Trailing comma selector group rejected");

        const std::string ext_gcss = R"gcss(
Button, ToggleButton { color: #111111; }
Panel > Button.primary.large { color: #222222; }
Window Button[data-role="save"][data-file$=".gxml"][data-id^="btn-"][data-tags*="gpu"][data-active] { background: #334455; }
Label + TextBox:focus-visible:error { color: #ff2233; }
Header ~ Footer { opacity: 0.75; }
Slider::part(thumb):hover { background: #00cc88; }
)gcss";
        auto ext_pkg = parseGxmlGcssRuntime("<Panel/>", ext_gcss);
        expect(static_cast<bool>(ext_pkg), "Extended GCSS parses cleanly");
        auto ext_aot = compileGxmlGcssToAot("<Panel/>", ext_gcss);
        expect(static_cast<bool>(ext_aot), "Extended GCSS AOT compiles");
        if (ext_pkg && ext_aot) {
            auto ext_loaded = loadGxmlGcssFromAot(*ext_aot);
            expect(static_cast<bool>(ext_loaded) && *ext_loaded == *ext_pkg, "Extended GCSS AOT roundtrip exact parity");

            const ThemeProfile th{};
            // 8-a) 선택자 그룹 + Child Combinator + Multi-Class + Descendant + Attribute 5종 매칭.
            GcssMatchContext ctx_btn;
            ctx_btn.target.tag = "Button";
            ctx_btn.target.classes = {"primary", "large"};
            ctx_btn.target.attributes = {
                {"data-role", "save"},
                {"data-file", "main.gxml"},
                {"data-id", "btn-ok"},
                {"data-tags", "d3d12-gpu-ui"},
                {"data-active", "true"},
            };
            ctx_btn.ancestors = {
                GcssMatchNode{"Panel", "", {}, {}, {}, ""},
                GcssMatchNode{"Window", "", {}, {}, {}, ""},
            };
            const auto st_btn = resolveGcssStyleInContext(*ext_loaded, ctx_btn, th);
            expect(st_btn.color == RenderColor{0x22, 0x22, 0x22, 255}, "Child combinator + multi-class color matched");
            expect(st_btn.background == RenderColor{0x33, 0x44, 0x55, 255}, "Descendant + 5 attribute operators matched");

            // 8-b) Adjacent Sibling(+) + 10종 Pseudo(:focus-visible + :error).
            GcssMatchContext ctx_txt;
            ctx_txt.target.tag = "TextBox";
            ctx_txt.target.pseudos = {GcssPseudoState::focus_visible, GcssPseudoState::error};
            ctx_txt.previous_siblings = {GcssMatchNode{"Label", "", {}, {}, {}, ""}};
            const auto st_txt = resolveGcssStyleInContext(*ext_loaded, ctx_txt, th);
            expect(st_txt.color == RenderColor{0xff, 0x22, 0x33, 255}, "Adjacent sibling + :focus-visible:error matched");

            // 8-c) General Sibling(~).
            GcssMatchContext ctx_ftr;
            ctx_ftr.target.tag = "Footer";
            ctx_ftr.previous_siblings = {
                GcssMatchNode{"Body", "", {}, {}, {}, ""},
                GcssMatchNode{"Header", "", {}, {}, {}, ""},
            };
            const auto st_ftr = resolveGcssStyleInContext(*ext_loaded, ctx_ftr, th);
            expect(std::abs(st_ftr.opacity - 0.75) < 1e-6, "General sibling (~) matched");

            // 8-d) Template Part ::part(thumb):hover.
            GcssMatchContext ctx_part;
            ctx_part.target.tag = "Slider";
            ctx_part.target.template_part = "thumb";
            ctx_part.target.pseudos = {GcssPseudoState::hover};
            const auto st_part = resolveGcssStyleInContext(*ext_loaded, ctx_part, th);
            expect(st_part.background == RenderColor{0x00, 0xcc, 0x88, 255}, "Template Part ::part(thumb):hover matched");
        }
    }

    // 9) P28-04: GCSS 5대 영역 속성(레이아웃/타이포/시각/GPU Material/Transition) 파싱·AOT 왕복·실제 Layout/DisplayList 반영 검증.
    {
        const std::string p28_04_gxml = R"gxml(
<Panel id="styled_root">
  <Button id="hero_btn" class="hero" text="Deploy Now"/>
</Panel>
)gxml";
        const std::string p28_04_gcss = R"gcss(
#styled_root {
    padding: 16px;
    gap: 12px;
    background: #141820;
}
Button.hero {
    width: 280px;
    height: 54px;
    min-width: 120px;
    max-width: 400px;
    margin: 4px;
    flex-grow: 1;
    font-family: "Segoe UI";
    font-size: 16px;
    font-weight: 700;
    color: #ffffff;
    background-gradient: linear-gradient(#2563eb, #7c3aed);
    border-color: #93c5fd;
    border-width: 2px;
    border-radius: 8px;
    box-shadow: 10px #000000;
    elevation: 4;
    transform: translate(2px, 3px);
    material: material(acrylic);
    blur-radius: 18px;
    tint-opacity: 0.72;
    transition: opacity 220ms;
}
)gcss";
        auto p_pkg = parseGxmlGcssRuntime(p28_04_gxml, p28_04_gcss);
        expect(static_cast<bool>(p_pkg), "P28-04 extended GCSS properties parsed");
        auto p_aot = compileGxmlGcssToAot(p28_04_gxml, p28_04_gcss);
        expect(static_cast<bool>(p_aot), "P28-04 extended GCSS AOT compiled");
        if (p_pkg && p_aot) {
            auto p_loaded = loadGxmlGcssFromAot(*p_aot);
            expect(static_cast<bool>(p_loaded) && *p_loaded == *p_pkg, "P28-04 extended GCSS AOT roundtrip exact parity");

            const ThemeProfile th{};
            const auto resolved = resolveGcssStyle(*p_loaded, "Button", "hero_btn", "hero", GcssPseudoState::none, th);
            expect(resolved.has_explicit_visual &&
                   resolved.extended.width == 280.0 && resolved.extended.height == 54.0 &&
                   resolved.extended.font_family == std::optional<std::string>{"Segoe UI"} &&
                   resolved.extended.font_size == 16.0 && resolved.extended.font_weight == 700u &&
                   resolved.extended.border_width == 2.0 && resolved.extended.border_radius == 8.0 &&
                   resolved.extended.gradient_start == std::optional<RenderColor>{RenderColor{0x25, 0x63, 0xeb, 255}} &&
                   resolved.extended.shadow_radius == 10.0 && resolved.extended.elevation == 4.0 &&
                   resolved.extended.translate_x == 2.0 && resolved.extended.translate_y == 3.0 &&
                   resolved.extended.blur_radius == 18.0 && resolved.extended.tint_opacity == 0.72 &&
                   resolved.extended.transition_property == std::optional<std::string>{"opacity"} &&
                   resolved.extended.transition_duration_ms == 220.0,
                   "All 5 GCSS property categories resolved accurately");

            // 실제 UiControlHost 마운트 -> Layout 크기가 GCSS(280x54)와 일치하고 DisplayList에 LinearGradient+DropShadow 포함 확인.
            auto tm = ThemeManager::create();
            auto tr = ControlTemplateRegistry::create();
            if (tm && tr) {
                std::shared_ptr<ThemeManager> tm_s = std::move(*tm);
                std::shared_ptr<ControlTemplateRegistry> tr_s = std::move(*tr);
                (void)registerAllOfficialThemes(*tm_s);
                (void)tm_s->setTheme("fluent2.dark");
                auto host_res = UiControlHost::create(tm_s, tr_s);
                if (host_res) {
                    auto mounted = (*host_res)->mountGxmlPackage(*p_loaded, {}, {});
                    expect(static_cast<bool>(mounted) && *mounted == 2u, "P28-04 GXML+GCSS mounted");
                    auto dl = (*host_res)->buildDisplayListForViewport({640.0, 480.0}, 1);
                    expect(static_cast<bool>(dl), "P28-04 DisplayList built");
                    const auto btn_b = (*host_res)->elementBounds("hero_btn");
                    expect(btn_b && std::abs(btn_b->width - 280.0) < 1e-6 && std::abs(btn_b->height - 54.0) < 1e-6,
                           "GCSS width/height applied to actual LayoutFrame bounds (280x54)");
                    bool saw_grad = false, saw_shadow = false;
                    if (dl) {
                        for (const auto& cmd : dl->commands()) {
                            if (std::holds_alternative<LinearGradient>(cmd)) saw_grad = true;
                            if (std::holds_alternative<DropShadow>(cmd)) saw_shadow = true;
                        }
                    }
                    expect(saw_grad && saw_shadow, "GCSS gradient and box-shadow emitted to DisplayList");
                }
            }
        }
    }

    // 10) P28-05: 통합 스타일 엔진(Cascade/Specificity/상속/var() 폴백/순환 변수 검출/theme()/Media Query/부분 재계산 캐시/AOT 왕복).
    {
        const std::string p28_05_gcss = R"gcss(
:root {
    --brand: #2563eb;
    --btn-bg: var(--brand);
    --cyc-a: var(--cyc-b);
    --cyc-b: var(--cyc-a);
}
Panel.parent {
    color: #e2e8f0;
    font-family: "Inter";
    font-size: 15px;
    --scoped-ink: #f59e0b;
}
Button.brand {
    background: var(--btn-bg);
    color: var(--scoped-ink);
}
Button.fallback {
    background: var(--undefined-token, #10b981);
    color: theme(accent);
}
Button.cycle {
    color: var(--cyc-a);
}
@media (min-width: 1024px) {
    Button.responsive { width: 320px; }
}
@media (max-width: 768px) {
    Button.responsive { width: 140px; }
}
@media (density: compact) {
    Button.responsive { height: 28px; }
}
)gcss";
        auto s_pkg = parseGxmlGcssRuntime("<Panel/>", p28_05_gcss);
        expect(static_cast<bool>(s_pkg), "P28-05 style engine GCSS parsed");
        auto s_aot = compileGxmlGcssToAot("<Panel/>", p28_05_gcss);
        expect(static_cast<bool>(s_aot), "P28-05 style engine AOT compiled");
        if (s_pkg && s_aot) {
            auto s_loaded = loadGxmlGcssFromAot(*s_aot);
            expect(static_cast<bool>(s_loaded) && *s_loaded == *s_pkg, "P28-05 AOT roundtrip exact parity");

            ThemeProfile th{};
            th.colors.accent = RenderColor{0x38, 0xbd, 0xf8, 255};
            GcssStyleEngine engine;
            engine.setTheme(th);
            engine.setMediaEnvironment(GcssMediaEnvironment{1280.0, 720.0, true, ThemeDensity::compact, 1.0});
            engine.setPackage(*s_loaded);

            // 10-a) 부모 상속 + 스코프 변수 + var() 체인 해석.
            GcssMatchContext p_ctx;
            p_ctx.target.tag = "Panel";
            p_ctx.target.classes = {"parent"};
            auto p_st = engine.resolveNode("parent_panel", p_ctx);
            expect(static_cast<bool>(p_st), "Parent panel style resolved");

            GcssMatchContext b_ctx;
            b_ctx.target.tag = "Button";
            b_ctx.target.classes = {"brand"};
            auto b_st = engine.resolveNode("brand_btn", b_ctx, p_st ? &(*p_st) : nullptr);
            expect(static_cast<bool>(b_st) &&
                   b_st->background == RenderColor{0x25, 0x63, 0xeb, 255} &&
                   b_st->color == RenderColor{0xf5, 0x9e, 0x0b, 255} &&
                   b_st->extended.font_family == std::optional<std::string>{"Inter"} &&
                   b_st->extended.font_size == 15.0,
                   "var() chain + scoped variable + font inheritance resolved");

            // 10-b) var() 폴백 + theme(accent) 토큰 해석.
            GcssMatchContext fb_ctx;
            fb_ctx.target.tag = "Button";
            fb_ctx.target.classes = {"fallback"};
            auto fb_st = engine.resolveNode("fallback_btn", fb_ctx);
            expect(static_cast<bool>(fb_st) &&
                   fb_st->background == RenderColor{0x10, 0xb9, 0x81, 255} &&
                   fb_st->color == RenderColor{0x38, 0xbd, 0xf8, 255},
                   "var() fallback and theme(accent) token resolved");

            // 10-c) 순환 변수 참조 엄격 검출.
            GcssMatchContext cyc_ctx;
            cyc_ctx.target.tag = "Button";
            cyc_ctx.target.classes = {"cycle"};
            auto cyc_st = engine.resolveNode("cycle_btn", cyc_ctx);
            expect(!cyc_st && cyc_st.error() == ErrorCode::evaluation_failed,
                   "Circular CSS variable reference detected and rejected");

            // 10-d) 부분 스타일 재계산 정확성 검증: --brand 변경 시 brand_btn만 무효화, fallback_btn은 캐시 히트.
            const auto recomputes_before = engine.recomputeCount();
            engine.setVariableOverride("--brand", "#ef4444");
            auto fb_again = engine.resolveNode("fallback_btn", fb_ctx);
            expect(static_cast<bool>(fb_again) && engine.recomputeCount() == recomputes_before,
                   "Unaffected node served from cache without recompute");
            auto b_again = engine.resolveNode("brand_btn", b_ctx, p_st ? &(*p_st) : nullptr);
            expect(static_cast<bool>(b_again) &&
                   b_again->background == RenderColor{0xef, 0x44, 0x44, 255} &&
                   engine.recomputeCount() == recomputes_before + 1u,
                   "Only affected node recomputed on variable override");

            // 10-e) Media Query (@media min-width / max-width / density) 검증.
            GcssMatchContext r_ctx;
            r_ctx.target.tag = "Button";
            r_ctx.target.classes = {"responsive"};
            auto r_wide = engine.resolveNode("resp_btn", r_ctx);
            expect(static_cast<bool>(r_wide) && r_wide->extended.width == 320.0 && r_wide->extended.height == 28.0,
                   "@media min-width:1024px and density:compact matched");
            engine.setMediaEnvironment(GcssMediaEnvironment{600.0, 800.0, false, ThemeDensity::comfortable, 1.0});
            auto r_narrow = engine.resolveNode("resp_btn", r_ctx);
            expect(static_cast<bool>(r_narrow) && r_narrow->extended.width == 140.0 && !r_narrow->extended.height.has_value(),
                   "@media max-width:768px switched cleanly");
        }
    }

    // 11) P28-06: 통합 진단(파일·행·열·코드·심각도·수정 후보·Compiler/LSP JSON) 및 공통 도구 메타데이터 검증.
    {
        // 11-a) 오류 + 경고 혼합 진단(태그 불일치 GXML001, 중복 id 경고 GXML101, 알 수 없는 GCSS 속성 GCSS003, 빈 규칙 경고 GCSS101).
        const std::string bad_gxml = "<Panel id=\"dup\">\n  <Button id=\"dup\"></Panel>";
        const std::string bad_gcss = "Button {}\nPanel { unknown-prop: 10px; }";
        const auto rep = analyzeGxmlGcssWithDiagnostics("views/main.gxml", bad_gxml, "styles/main.gcss", bad_gcss);
        expect(rep.hasErrors() && !rep.package.has_value(), "Diagnostics report errors and withhold package");
        expect(rep.errorCount() >= 2u && rep.warningCount() >= 2u, "Distinguishes errors and warnings");
        const std::string compiler_txt = rep.toCompilerText();
        const std::string lsp_json = rep.toLspDiagnosticsJson();
        expect(compiler_txt.find("views/main.gxml:2:") != std::string::npos &&
               compiler_txt.find("GXML001") != std::string::npos &&
               compiler_txt.find("GXML101") != std::string::npos &&
               compiler_txt.find("GCSS003") != std::string::npos &&
               compiler_txt.find("GCSS101") != std::string::npos &&
               compiler_txt.find("suggestion:") != std::string::npos,
               "Compiler text diagnostic includes file/line/col/code/suggestions");
        expect(lsp_json.find("\"severity\":1") != std::string::npos &&
               lsp_json.find("\"severity\":2") != std::string::npos &&
               lsp_json.find("\"code\":\"GXML001\"") != std::string::npos,
               "LSP JSON diagnostic includes severity/code/range");

        // 11-b) 순환 변수 진단(GCSS004).
        const auto cyc_rep = analyzeGxmlGcssWithDiagnostics(
            "views/ok.gxml", "<Panel id=\"ok\"/>",
            "styles/cyc.gcss", ":root { --x: var(--y); --y: var(--x); }");
        expect(cyc_rep.hasErrors() && cyc_rep.toCompilerText().find("GCSS004") != std::string::npos,
               "Circular CSS variable produces GCSS004 diagnostic");

        // 11-c) 정상 문서 진단 0건 + 패키지 반환.
        const auto ok_rep = analyzeGxmlGcssWithDiagnostics(
            "views/ok.gxml", "<Panel id=\"ok\"><Button id=\"go\" text=\"Go\"/></Panel>",
            "styles/ok.gcss", "Button { color: #ffffff; width: 120px; }");
        expect(!ok_rep.hasErrors() && ok_rep.warningCount() == 0u && ok_rep.package.has_value(),
               "Clean GXML/GCSS produces zero diagnostics and valid package");

        // 11-d) Compiler/Designer/LSP 공통 메타데이터 검증.
        const std::string meta_json = GxmlToolingMetadata::exportMetadataJson();
        expect(GxmlToolingMetadata::standardControlTags().size() >= 50u &&
               GxmlToolingMetadata::standardGcssProperties().size() >= 25u &&
               meta_json.find("\"CodeEditor\"") != std::string::npos &&
               meta_json.find("\"background-gradient\"") != std::string::npos &&
               meta_json.find("\"focus-visible\"") != std::string::npos &&
               meta_json.find("\"accent\"") != std::string::npos,
               "Shared tooling metadata JSON exports all controls, properties, pseudos, and theme tokens");
    }

    if (g_failures == 0) {
        std::cout << "core_gxml_advanced_contracts PASS "
                  << "(aot_bytes=" << aot_bytes->size()
                  << ", exact_parity=true"
                  << ", 500x_runtime_ms=" << runtime_ms
                  << ", 500x_aot_ms=" << aot_ms
                  << ", speedup=" << speedup << "x)\n";
        return 0;
    }
    std::cerr << "core_gxml_advanced_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}
