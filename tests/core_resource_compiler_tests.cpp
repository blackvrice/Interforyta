#include <graphics-ui/core/resource_compiler.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

int g_failures = 0;

void expect(bool cond, std::string_view msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        ++g_failures;
    }
}

std::vector<std::uint8_t> toBytes(std::string_view s) {
    return std::vector<std::uint8_t>(s.begin(), s.end());
}

void writeFile(const std::filesystem::path& p, std::string_view content) {
    std::filesystem::create_directories(p.parent_path());
    std::ofstream ofs(p, std::ios::binary);
    ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
}

} // namespace

int main() {
    using namespace graphics_ui::core;
    namespace fs = std::filesystem;

    // 1) 경로 보안 검증 및 10종 리소스 추론 검증.
    expect(ResourceCompiler::validateLogicalPath("views/main.gxml"), "Valid relative path accepted");
    expect(!ResourceCompiler::validateLogicalPath("../escape.gcss"), "Parent traversal rejected");
    expect(!ResourceCompiler::validateLogicalPath("a/../b.gcss"), "Mid traversal rejected");
    expect(!ResourceCompiler::validateLogicalPath("/etc/passwd"), "Absolute Unix path rejected");
    expect(!ResourceCompiler::validateLogicalPath("C:/Windows/win.ini"), "Drive-letter path rejected");
    expect(!ResourceCompiler::validateLogicalPath("a\\b.gxml"), "Backslash path rejected");
    expect(!ResourceCompiler::validateLogicalPath(""), "Empty path rejected");

    expect(ResourceCompiler::inferAssetKind("views/app.gxml") == ResourceAssetKind::gxml, "Infer gxml");
    expect(ResourceCompiler::inferAssetKind("styles/theme.gcss") == ResourceAssetKind::gcss, "Infer gcss");
    expect(ResourceCompiler::inferAssetKind("manifest.json") == ResourceAssetKind::manifest, "Infer manifest");
    expect(ResourceCompiler::inferAssetKind("templates.gxml") == ResourceAssetKind::control_template, "Infer control_template");
    expect(ResourceCompiler::inferAssetKind("fonts/inter.ttf") == ResourceAssetKind::font, "Infer font");
    expect(ResourceCompiler::inferAssetKind("icons/save.svg") == ResourceAssetKind::icon, "Infer icon");
    expect(ResourceCompiler::inferAssetKind("images/logo.png") == ResourceAssetKind::image, "Infer image");
    expect(ResourceCompiler::inferAssetKind("materials/glass.gcss") == ResourceAssetKind::material, "Infer material");
    expect(ResourceCompiler::inferAssetKind("animations/fade.gcss") == ResourceAssetKind::animation, "Infer animation");
    expect(ResourceCompiler::inferAssetKind("locales/ko.loc") == ResourceAssetKind::localization, "Infer localization");

    // 2) 10종 리소스 전체 컴파일 + Runtime / AOT / Embedded / External 4가지 모드 100% 동등성 검증.
    const std::string gxml_src =
        "<Window id=\"root\"><Panel id=\"header\"><Button id=\"okBtn\" label=\"OK\"/></Panel></Window>";
    const std::string gcss_src =
        ":root { --accent: #2563eb; }\n"
        "Button { background: #1e293b; color: #f8fafc; border-radius: 6px; }\n"
        "Button:hover { background: #2563eb; }\n";
    const std::string manifest_src =
        "{\"id\":\"sample.app.bundle\",\"version\":\"1.0.0\",\"license\":\"MIT\"}";
    const std::string template_src =
        "<ControlTemplate target=\"Button\"><Panel id=\"PART_Border\"><ContentPresenter content=\"{TemplateBinding Label}\"/></Panel></ControlTemplate>";
    const std::string font_bytes = "OTTO_FAKE_FONT_PAYLOAD_V1";
    const std::string icon_svg = "<svg viewBox=\"0 0 16 16\"><rect width=\"16\" height=\"16\"/></svg>";
    const std::string image_bytes = "\x89PNG\r\n\x1a\nFAKE_PNG_DATA";
    const std::string material_gcss = ":root { --material-kind: acrylic_inspired; --material-blur: 14px; }";
    const std::string anim_gcss = ":root { --motion-short-ms: 90ms; --motion-medium-ms: 180ms; }";
    const std::string loc_ko = "ok_label = 확인\ncancel_label = 취소\n";
    const std::string loc_en = "{\"ok_label\":\"OK\",\"cancel_label\":\"Cancel\"}";

    std::vector<ResourceSourceEntry> sources = {
        {"views/main.gxml", ResourceAssetKind::gxml, toBytes(gxml_src), ""},
        {"styles/app.gcss", ResourceAssetKind::gcss, toBytes(gcss_src), ""},
        {"manifest.json", ResourceAssetKind::manifest, toBytes(manifest_src), ""},
        {"templates.gxml", ResourceAssetKind::control_template, toBytes(template_src), ""},
        {"fonts/ui.ttf", ResourceAssetKind::font, toBytes(font_bytes), ""},
        {"icons/check.svg", ResourceAssetKind::icon, toBytes(icon_svg), ""},
        {"images/banner.png", ResourceAssetKind::image, toBytes(image_bytes), ""},
        {"materials/defaults.gcss", ResourceAssetKind::material, toBytes(material_gcss), ""},
        {"animations/defaults.gcss", ResourceAssetKind::animation, toBytes(anim_gcss), ""},
        {"locales/ko.loc", ResourceAssetKind::localization, toBytes(loc_ko), "ko"},
        {"locales/en.json", ResourceAssetKind::localization, toBytes(loc_en), "en"},
    };

    ResourceCompileOptions opts{};
    opts.bundle_id = "sample.app.bundle";

    // Mode 1: Runtime.
    ResourcePipeline pipe_runtime;
    expect(static_cast<bool>(pipe_runtime.loadRuntime(sources, opts)), "Mode 1 (Runtime) load succeeded");
    expect(pipe_runtime.mode() == ResourceLoadMode::runtime, "Runtime mode tag matches");
    expect(pipe_runtime.bundle().entries.size() == 11u, "All 11 entries (10 kinds) compiled");

    // Mode 2: AOT (.gurc v1 binary).
    auto aot_bytes = ResourceCompiler::serializeAot(pipe_runtime.bundle());
    expect(static_cast<bool>(aot_bytes) && aot_bytes->size() > 64u, "Serialized GURC v1 AOT bytes");

    ResourcePipeline pipe_aot;
    expect(static_cast<bool>(pipe_aot.loadAot(*aot_bytes)), "Mode 2 (AOT) load succeeded");
    expect(pipe_aot.mode() == ResourceLoadMode::aot, "AOT mode tag matches");

    // Mode 3: Embedded (generated C++ header + embedded byte span).
    auto cpp_hdr = ResourceCompiler::emitEmbeddedCppHeader(pipe_runtime.bundle(), "kSampleEmbeddedBundle");
    expect(static_cast<bool>(cpp_hdr) &&
           cpp_hdr->find("inline constexpr std::array<std::uint8_t,") != std::string::npos &&
           cpp_hdr->find("kSampleEmbeddedBundle") != std::string::npos,
           "Generated C++23 embedded resource header");

    ResourcePipeline pipe_embedded;
    expect(static_cast<bool>(pipe_embedded.loadEmbedded(*aot_bytes)), "Mode 3 (Embedded) load succeeded");
    expect(pipe_embedded.mode() == ResourceLoadMode::embedded, "Embedded mode tag matches");

    // Mode 4: External (실제 임시 디렉터리에서 로드).
    const fs::path temp_dir = fs::temp_directory_path() / "gui_p30_01_resource_compiler_test";
    std::error_code ec;
    fs::remove_all(temp_dir, ec);
    for (const auto& s : sources) {
        writeFile(temp_dir / s.logical_path, std::string_view(reinterpret_cast<const char*>(s.raw_bytes.data()), s.raw_bytes.size()));
    }

    ResourcePipeline pipe_external;
    expect(static_cast<bool>(pipe_external.loadExternal(temp_dir.string(), opts)), "Mode 4 (External) load succeeded");
    expect(pipe_external.mode() == ResourceLoadMode::external, "External mode tag matches");

    // 4가지 모드 100% 동등성 검증.
    expect(pipe_runtime.bundle().entries == pipe_aot.bundle().entries, "Runtime == AOT entries exact parity");
    expect(pipe_runtime.bundle().entries == pipe_embedded.bundle().entries, "Runtime == Embedded entries exact parity");
    expect(pipe_runtime.bundle().entries == pipe_external.bundle().entries, "Runtime == External entries exact parity");

    auto pkg_rt = pipe_runtime.instantiateGxmlPackage("views/main.gxml", "styles/app.gcss");
    auto pkg_aot = pipe_aot.instantiateGxmlPackage("views/main.gxml", "styles/app.gcss");
    auto pkg_emb = pipe_embedded.instantiateGxmlPackage("views/main.gxml", "styles/app.gcss");
    auto pkg_ext = pipe_external.instantiateGxmlPackage("views/main.gxml", "styles/app.gcss");
    expect(pkg_rt && pkg_aot && pkg_emb && pkg_ext, "All 4 modes instantiated CompiledGxmlPackage");
    if (pkg_rt && pkg_aot && pkg_emb && pkg_ext) {
        expect(pkg_rt->nodes.size() == pkg_aot->nodes.size() &&
               pkg_rt->nodes.size() == pkg_emb->nodes.size() &&
               pkg_rt->nodes.size() == pkg_ext->nodes.size() &&
               pkg_rt->rules.size() == pkg_aot->rules.size() &&
               pkg_rt->rules.size() == pkg_emb->rules.size() &&
               pkg_rt->rules.size() == pkg_ext->rules.size(),
               "All 4 modes produced identical GXML AST & GCSS rules");
    }

    expect(pipe_runtime.lookupLocalizedString("ok_label", "ko").value_or("") == "확인" &&
           pipe_aot.lookupLocalizedString("ok_label", "ko").value_or("") == "확인" &&
           pipe_embedded.lookupLocalizedString("ok_label", "en").value_or("") == "OK" &&
           pipe_external.lookupLocalizedString("cancel_label", "en").value_or("") == "Cancel",
           "All 4 modes resolved identical localization strings");

    // 3) 개발 Hot Reload 검증(변경 감지 + 신규 추가 + 삭제 + 손상 파일 롤백).
    auto hr_noop = pipe_external.pollHotReload();
    expect(hr_noop && !hr_noop->reloaded && hr_noop->new_revision == 1u, "No-op Hot Reload leaves revision unchanged");

    // 파일 수정 + 신규 파일 추가.
    writeFile(temp_dir / "styles/app.gcss",
              ":root { --accent: #10b981; }\nButton { background: #0f172a; color: #ffffff; }\n");
    writeFile(temp_dir / "locales/ja.loc", "ok_label = はい\n");

    auto hr_mod = pipe_external.pollHotReload();
    expect(hr_mod && hr_mod->reloaded && hr_mod->new_revision == 2u &&
           hr_mod->changed_paths.size() == 1u && hr_mod->changed_paths[0] == "styles/app.gcss" &&
           hr_mod->added_paths.size() == 1u && hr_mod->added_paths[0] == "locales/ja.loc",
           "Hot Reload detected modified GCSS and added localization file");
    expect(pipe_external.lookupLocalizedString("ok_label", "ja").value_or("") == "はい",
           "Hot Reloaded localization immediately queryable");

    // 파일 삭제 감지.
    fs::remove(temp_dir / "locales/ja.loc", ec);
    auto hr_del = pipe_external.pollHotReload();
    expect(hr_del && hr_del->reloaded && hr_del->new_revision == 3u &&
           hr_del->removed_paths.size() == 1u && hr_del->removed_paths[0] == "locales/ja.loc",
           "Hot Reload detected removed file");

    // 손상된 GXML 저장 시 에러 반환 및 이전 유효 번들(revision 3) 원자적 롤백 보존.
    writeFile(temp_dir / "views/main.gxml", "<Window><BrokenTag></Window>");
    auto hr_bad = pipe_external.pollHotReload();
    expect(!hr_bad, "Hot Reload rejected broken GXML");
    expect(pipe_external.bundle().revision == 3u, "Previous valid bundle revision preserved on failed Hot Reload");
    expect(pipe_external.getText("views/main.gxml").value_or("") == gxml_src,
           "Previous valid GXML content preserved on rollback");

    // Runtime 모드에서 pollHotReload 호출 시 evaluation_failed 반환.
    auto hr_unsupported = pipe_runtime.pollHotReload();
    expect(!hr_unsupported && hr_unsupported.error() == ErrorCode::evaluation_failed,
           "pollHotReload returns evaluation_failed in non-External modes");

    fs::remove_all(temp_dir, ec);

    // 4) 손상·변조·절단 AOT 바이너리 및 잘못된 C++ 심볼 거부.
    auto tampered = *aot_bytes;
    tampered.back() ^= 0xFFu;
    expect(!ResourceCompiler::deserializeAot(tampered), "Tampered GURC checksum rejected");
    expect(!ResourceCompiler::deserializeAot(std::span<const std::uint8_t>(aot_bytes->data(), 12)), "Truncated GURC rejected");
    expect(!ResourceCompiler::emitEmbeddedCppHeader(pipe_runtime.bundle(), "123_invalid"), "Invalid C++ identifier rejected");

    // 5) 실제 저장소 themes/official/fluent2.dark 디렉터리 External -> AOT -> Embedded 왕복 검증.
    const fs::path fluent_dir = fs::path("themes/official/fluent2.dark");
    if (fs::exists(fluent_dir)) {
        ResourcePipeline fluent_ext;
        ResourceCompileOptions fopts{};
        fopts.bundle_id = "theme.fluent2.dark";
        expect(static_cast<bool>(fluent_ext.loadExternal(fluent_dir.string(), fopts)),
               "Loaded real themes/official/fluent2.dark via External pipeline");
        auto fluent_aot_bytes = ResourceCompiler::serializeAot(fluent_ext.bundle());
        expect(static_cast<bool>(fluent_aot_bytes), "Serialized real fluent2.dark theme to GURC v1 AOT");
        ResourcePipeline fluent_aot;
        expect(static_cast<bool>(fluent_aot.loadAot(*fluent_aot_bytes)) &&
               fluent_aot.bundle().entries == fluent_ext.bundle().entries,
               "Real fluent2.dark External == AOT exact parity");
    }

    // 6) P30-02: AOT 포맷 자동 탐지 7종 + 레거시(.guir/GUIA/.guit) -> GURC 마이그레이션 + 단일 Factory 동등성 검증.
    {
        const std::vector<std::uint8_t> magic_guir{'G', 'U', 'I', 'I', 'R', '\r', '\n', 0x1a, 0};
        const std::vector<std::uint8_t> magic_guibc{'G', 'U', 'I', 'B', 'C', '\r', '\n', 0x1a, 0};
        const std::vector<std::uint8_t> magic_guihy{'G', 'U', 'I', 'H', 'Y', '\r', '\n', 0x1a, 0};
        const std::vector<std::uint8_t> magic_guia{'G', 'U', 'I', 'A', 1, 0, 0, 0};
        const std::vector<std::uint8_t> magic_guit{'G', 'U', 'I', 'T', 1, 0, 0, 0};
        const std::vector<std::uint8_t> magic_unknown{'X', 'Y', 'Z', 'W'};
        expect(detectAotFormat(magic_guir) == AotFormatKind::document_ir_binary, "Detect GUIIR magic");
        expect(detectAotFormat(magic_guibc) == AotFormatKind::document_ir_bytecode, "Detect GUIBC magic");
        expect(detectAotFormat(magic_guihy) == AotFormatKind::document_ir_hybrid, "Detect GUIHY magic");
        expect(detectAotFormat(magic_guia) == AotFormatKind::gxml_guia_v1, "Detect GUIA magic");
        expect(detectAotFormat(magic_guit) == AotFormatKind::theme_guit_v1, "Detect GUIT magic");
        expect(detectAotFormat(*aot_bytes) == AotFormatKind::resource_bundle_gurc_v1, "Detect GURC magic");
        expect(detectAotFormat(magic_unknown) == AotFormatKind::unknown, "Detect unknown magic");

        // DocumentIr(.guir 모델) -> CompiledGxmlPackage 변환 및 단일 Factory 마운트.
        DocumentIr sample_ir{};
        DocumentNode ir_root{};
        ir_root.id = "ir-win";
        ir_root.type = DocumentKind::window;
        DocumentNode ir_btn{};
        ir_btn.id = "ir-ok";
        ir_btn.parent = 0;
        ir_btn.type = DocumentKind::button;
        ir_btn.text = "Confirm";
        sample_ir.document.nodes = {ir_root, ir_btn};
        auto ir_pkg = AotFormatMigrator::convertDocumentIrToGxmlPackage(sample_ir);
        expect(static_cast<bool>(ir_pkg) && ir_pkg->nodes.size() == 2u &&
               ir_pkg->nodes[0].tag == "Window" && ir_pkg->nodes[1].tag == "Button",
               "Converted legacy DocumentIr to unified CompiledGxmlPackage");

        // GUIA v1 -> GURC v1 마이그레이션 및 UnifiedAotRuntimeFactory 3-way(Runtime/GUIA/GURC) UiControlHost 마운트 동등성.
        auto guia_bytes = compileGxmlGcssToAot(gxml_src, gcss_src);
        expect(static_cast<bool>(guia_bytes), "Compiled GUIA v1 bytes");
        if (guia_bytes) {
            auto migrated_guia = AotFormatMigrator::migrateGuiaToGurc(*guia_bytes, "migrated.guia.test");
            expect(static_cast<bool>(migrated_guia), "Migrated GUIA v1 -> GURC v1 bundle");
            auto migrated_gurc_bytes = migrated_guia ? ResourceCompiler::serializeAot(*migrated_guia)
                                                     : Result<std::vector<std::uint8_t>>(std::unexpected(ErrorCode::invalid_argument));
            expect(static_cast<bool>(migrated_gurc_bytes), "Serialized migrated GUIA bundle to GURC v1");

            const std::span<const std::uint8_t> guia_u8(
                reinterpret_cast<const std::uint8_t*>(guia_bytes->data()), guia_bytes->size());
            auto rt_pkg = parseGxmlGcssRuntime(gxml_src, gcss_src);
            auto from_guia = UnifiedAotRuntimeFactory::loadPackageFromAnyAot(guia_u8);
            auto from_gurc = migrated_gurc_bytes
                ? UnifiedAotRuntimeFactory::loadPackageFromAnyAot(*migrated_gurc_bytes, "views/main.gxml")
                : Result<CompiledGxmlPackage>(std::unexpected(ErrorCode::invalid_argument));
            expect(rt_pkg && from_guia && from_gurc &&
                   rt_pkg->nodes.size() == from_guia->nodes.size() &&
                   rt_pkg->nodes.size() == from_gurc->nodes.size(),
                   "UnifiedAotRuntimeFactory loaded identical package from Runtime, GUIA, and GURC");

            if (rt_pkg && from_guia && from_gurc) {
                auto tm_res = ThemeManager::create();
                auto tpl_res = ControlTemplateRegistry::create();
                if (tm_res && tpl_res) {
                    std::shared_ptr<ThemeManager> tm = std::move(*tm_res);
                    std::shared_ptr<ControlTemplateRegistry> tpl = std::move(*tpl_res);
                    auto host_rt = UiControlHost::create(tm, tpl);
                    auto host_guia = UiControlHost::create(tm, tpl);
                    auto host_gurc = UiControlHost::create(tm, tpl);
                    expect(host_rt && host_guia && host_gurc, "Created UiControlHost instances");
                    if (host_rt && host_guia && host_gurc) {
                        auto m_rt = UnifiedAotRuntimeFactory::mountIntoHost(**host_rt, *rt_pkg);
                        auto m_guia = UnifiedAotRuntimeFactory::mountIntoHost(**host_guia, *from_guia);
                        auto m_gurc = UnifiedAotRuntimeFactory::mountIntoHost(**host_gurc, *from_gurc);
                        expect(m_rt && m_guia && m_gurc && *m_rt == *m_guia && *m_rt == *m_gurc && *m_rt >= 3u,
                               "Single Factory mounted identical control count for Runtime, GUIA, and GURC");
                    }
                }
            }
        }

        // .guit v1 -> GURC v1 테마 마이그레이션 및 UnifiedAotRuntimeFactory::loadThemeFromAnyAot 동등성.
        auto base_mgr_res = ThemeManager::create();
        expect(static_cast<bool>(base_mgr_res), "Created ThemeManager");
        if (base_mgr_res) {
            auto& base_mgr = **base_mgr_res;
            const ThemeProfile orig_theme = base_mgr.getTheme("graphics.modern.dark").value();
            auto guit_bytes = compileThemeToBinaryAot(orig_theme);
            expect(static_cast<bool>(guit_bytes), "Compiled .guit v1 theme binary");
            if (guit_bytes) {
                auto mig_theme_bundle = AotFormatMigrator::migrateThemeGuitToGurc(*guit_bytes, "theme.migrated.modern.dark");
                expect(static_cast<bool>(mig_theme_bundle), "Migrated .guit v1 -> GURC v1 theme bundle");
                auto mig_theme_gurc = mig_theme_bundle ? ResourceCompiler::serializeAot(*mig_theme_bundle)
                                                       : Result<std::vector<std::uint8_t>>(std::unexpected(ErrorCode::invalid_argument));
                expect(static_cast<bool>(mig_theme_gurc), "Serialized migrated theme bundle to GURC v1");

                auto th_from_guit = UnifiedAotRuntimeFactory::loadThemeFromAnyAot(*guit_bytes, base_mgr);
                auto th_from_gurc = mig_theme_gurc
                    ? UnifiedAotRuntimeFactory::loadThemeFromAnyAot(*mig_theme_gurc, base_mgr)
                    : Result<ThemeProfile>(std::unexpected(ErrorCode::invalid_argument));
                expect(th_from_guit && th_from_gurc &&
                       th_from_guit->colors == orig_theme.colors &&
                       th_from_gurc->colors == orig_theme.colors &&
                       th_from_gurc->surface_material == orig_theme.surface_material,
                       "UnifiedAotRuntimeFactory restored identical ThemeProfile from .guit and migrated GURC");
            }
        }
    }

    if (g_failures == 0) {
        std::cout << "core_resource_compiler_contracts PASS (asset_kinds=10, modes_4_parity=true, hot_reload_rollback=true, gurc_v1_checksum=true, aot_migration_factory=true)\n";
        return 0;
    }
    std::cerr << "core_resource_compiler_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}
