// P25-01: GXML/GCSS 언어 확장(Two-Way/ValueConverter/Validation/g:if/g:for/Theme Resource/Pseudo/Specificity/Keyframe/Material)
// 및 바이너리 AOT 사전 컴파일 Parity/성능 벤치마크·Hot Reload 계약 테스트.

#include <graphics-ui/core/gxml_advanced.hpp>
#include <graphics-ui/core/official_themes.hpp>

#include <chrono>
#include <cmath>
#include <iostream>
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
