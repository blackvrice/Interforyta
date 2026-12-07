#include <graphics-ui/core/gxml_advanced.hpp>
#include <graphics-ui/core/resource_compiler.hpp>
#include <graphics-ui/core/theme_engine.hpp>
#include <graphics-ui/core/theme_package.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <random>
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

std::uint64_t fnv1a64(std::span<const std::uint8_t> bytes) noexcept {
    std::uint64_t h = 14695981039346656037ull;
    for (std::uint8_t b : bytes) {
        h ^= b;
        h *= 1099511628211ull;
    }
    return h;
}

void writeHeaderChecksum(std::vector<std::uint8_t>& buf) {
    if (buf.size() < 16) return;
    const std::uint64_t cs = fnv1a64(std::span<const std::uint8_t>(buf.data() + 16, buf.size() - 16));
    for (int i = 0; i < 8; ++i) {
        buf[8 + i] = static_cast<std::uint8_t>((cs >> (i * 8)) & 0xFFu);
    }
}

} // namespace

int main() {
    using namespace graphics_ui::core;
    namespace fs = std::filesystem;

    auto mgr_res = ThemeManager::create();
    expect(static_cast<bool>(mgr_res), "Created ThemeManager");
    if (!mgr_res) return 1;
    auto& mgr = **mgr_res;
    const ThemeProfile base_theme = mgr.getTheme("graphics.modern.dark").value();

    ThemePackageBundle valid_bundle{};
    valid_bundle.manifest.id = "sec.valid.theme";
    valid_bundle.manifest.version = "1.0.0";
    valid_bundle.manifest.min_graphics_ui_version = "1.0.0";
    valid_bundle.manifest.license = "MIT";
    valid_bundle.manifest.resource_files = {"tokens.gcss"};
    valid_bundle.manifest.total_bytes = 64;
    valid_bundle.display_name = "Security Baseline";
    valid_bundle.design_language = "Modern";
    valid_bundle.tokens_gcss = ":root { --color-background: #12141a; --color-text-primary: #eef1f8; }";
    valid_bundle.license_text = "MIT";

    // =========================================================================
    // Part A: 15종 보안 공격 벡터 100% 차단 검증 (P30-04).
    // =========================================================================
    int blocked_vectors = 0;

    // V1. Path Traversal (../, a/../b).
    {
        ThemePackageBundle b = valid_bundle;
        b.manifest.resource_files = {"../secret.gcss"};
        const bool ok = !loadThemeFromPackageBundle(b, mgr) &&
                        !ResourceCompiler::validateLogicalPath("../secret.gcss") &&
                        !ResourceCompiler::validateLogicalPath("themes/../../etc/passwd");
        expect(ok, "V1: Path traversal blocked");
        if (ok) ++blocked_vectors;
    }

    // V2. Symlink Escape (임시 디렉터리 내 심볼릭 링크 생성 가능 시 실제 차단, 권한 부족 시 경계 테스트).
    {
        const fs::path tmp = fs::temp_directory_path() / "gui_p30_04_symlink_test";
        std::error_code ec;
        fs::remove_all(tmp, ec);
        fs::create_directories(tmp, ec);
        const fs::path outside = fs::temp_directory_path() / "gui_p30_04_outside.gcss";
        {
            std::ofstream ofs(outside, std::ios::binary);
            ofs << ":root { --color-background: #111111; }";
        }
        bool symlink_created = false;
        fs::create_symlink(outside, tmp / "escape.gcss", ec);
        if (!ec) symlink_created = true;
        bool ok = true;
        if (symlink_created) {
            ok = !ResourceCompiler::loadFromDirectory(tmp.string());
        } else {
            // 비관리자 Windows에서 심볼릭 링크 생성 권한이 없으면 상대 탈출 경로 거부로 보조 검증.
            ok = !ResourceCompiler::validateLogicalPath("./escape.gcss") &&
                 !ResourceCompiler::validateLogicalPath("../gui_p30_04_outside.gcss");
        }
        fs::remove_all(tmp, ec);
        fs::remove(outside, ec);
        expect(ok, "V2: Symlink escape / boundary escape blocked");
        if (ok) ++blocked_vectors;
    }

    // V3. 절대 경로 (Unix / Windows 드라이브 / UNC).
    {
        ThemePackageBundle b = valid_bundle;
        b.manifest.resource_files = {"/etc/passwd"};
        const bool ok = !loadThemeFromPackageBundle(b, mgr) &&
                        !ResourceCompiler::validateLogicalPath("/etc/passwd") &&
                        !ResourceCompiler::validateLogicalPath("C:/Windows/System32/cmd.exe") &&
                        !ResourceCompiler::validateLogicalPath("\\\\server\\share\\x.gcss");
        expect(ok, "V3: Absolute path blocked");
        if (ok) ++blocked_vectors;
    }

    // V4. NUL 바이트 / 백슬래시 / 콜론 경로 주입.
    {
        std::string nul_path = "styles/app";
        nul_path.push_back('\0');
        nul_path += ".gcss";
        const bool ok = !ResourceCompiler::validateLogicalPath(nul_path) &&
                        !ResourceCompiler::validateLogicalPath("styles\\app.gcss") &&
                        !ResourceCompiler::validateLogicalPath("styles:stream.gcss");
        expect(ok, "V4: NUL / backslash / colon path injection blocked");
        if (ok) ++blocked_vectors;
    }

    // V5. 순환 상속 (Self-cycle 및 A->B->A).
    {
        ThemeProfile self_cyc = base_theme;
        self_cyc.id = "sec.cycle.self";
        self_cyc.parent_theme_id = "sec.cycle.self";
        auto r_self = mgr.registerTheme(self_cyc);

        ThemeProfile a = base_theme;
        a.id = "sec.cycle.a";
        a.parent_theme_id = "graphics.modern.dark";
        (void)mgr.registerTheme(a);
        ThemeProfile b = base_theme;
        b.id = "sec.cycle.b";
        b.parent_theme_id = "sec.cycle.a";
        (void)mgr.registerTheme(b);
        a.parent_theme_id = "sec.cycle.b";
        auto r_ab = mgr.registerTheme(a);

        const bool ok = !r_self && r_self.error() == ErrorCode::dependency_cycle &&
                        !r_ab && r_ab.error() == ErrorCode::dependency_cycle;
        expect(ok, "V5: Cyclic theme inheritance blocked");
        if (ok) ++blocked_vectors;
    }

    // V6. Integer Overflow (0xFFFFFFFF 길이/카운트 조작).
    {
        auto guit = compileThemeToBinaryAot(base_theme).value();
        guit[16] = 13u;
        guit.push_back(0x99u); guit.push_back(0x09u);
        guit.push_back(0xFFu); guit.push_back(0xFFu); guit.push_back(0xFFu); guit.push_back(0xFFu);
        writeHeaderChecksum(guit);

        auto gurc_bundle = ResourceCompiler::compileFromSources(
            {{"views/main.gxml", ResourceAssetKind::gxml, toBytes("<Panel/>"), ""}}).value();
        auto gurc = ResourceCompiler::serializeAot(gurc_bundle).value();
        // entry_count를 0xFFFFFFFF로 조작.
        if (gurc.size() > 40) {
            const std::size_t id_len = gurc[16];
            const std::size_t count_off = 16 + 4 + id_len + 8;
            if (count_off + 4 <= gurc.size()) {
                gurc[count_off] = 0xFFu;
                gurc[count_off + 1] = 0xFFu;
                gurc[count_off + 2] = 0xFFu;
                gurc[count_off + 3] = 0xFFu;
                writeHeaderChecksum(gurc);
            }
        }
        const bool ok = !loadThemeFromBinaryAot(guit) && !ResourceCompiler::deserializeAot(gurc);
        expect(ok, "V6: Integer overflow in binary headers/TLV blocked");
        if (ok) ++blocked_vectors;
    }

    // V7. NaN / +Inf / -Inf 주입 (GCSS 텍스트 및 바이너리 AOT).
    {
        ThemePackageBundle b_nan = valid_bundle;
        b_nan.tokens_gcss = ":root { --spacing-unit: NaN; }";
        ThemePackageBundle b_inf = valid_bundle;
        b_inf.tokens_gcss = ":root { --material-blur: inf; }";
        ThemeProfile p_nan = base_theme;
        p_nan.spacing.unit = std::numeric_limits<double>::quiet_NaN();
        const bool ok = !loadThemeFromPackageBundle(b_nan, mgr) &&
                        !loadThemeFromPackageBundle(b_inf, mgr) &&
                        !compileThemeToBinaryAot(p_nan);
        expect(ok, "V7: NaN/Inf numeric injection blocked");
        if (ok) ++blocked_vectors;
    }

    // V8. 손상 UTF-8 (Overlong, Surrogate, Truncated, Invalid lead).
    {
        const std::string bad_utf8_overlong("\xC0\xAF", 2);
        const std::string bad_utf8_surrogate("\xED\xA0\x80", 3);
        const std::string bad_utf8_trunc("\xE2\x82", 2);
        const std::string bad_utf8_ff("\xFF\xFE", 2);

        ThemePackageBundle b_u = valid_bundle;
        b_u.display_name = "Bad" + bad_utf8_surrogate;

        const bool ok = !loadThemeFromPackageBundle(b_u, mgr) &&
                        !ResourceCompiler::compileFromSources({{"views/a.gxml", ResourceAssetKind::gxml, toBytes("<Panel id=\"" + bad_utf8_overlong + "\"/>"), ""}}) &&
                        !ResourceCompiler::compileFromSources({{"styles/a.gcss", ResourceAssetKind::gcss, toBytes(":root { --x: " + bad_utf8_trunc + "; }"), ""}}) &&
                        !ResourceCompiler::compileFromSources({{"locales/ko.loc", ResourceAssetKind::localization, toBytes("k = " + bad_utf8_ff), "ko"}});
        expect(ok, "V8: Malformed UTF-8 (overlong/surrogate/truncated/0xFF) blocked");
        if (ok) ++blocked_vectors;
    }

    // V9. 압축 폭탄 / 크기 폭탄 (max_entry_bytes / max_total_bytes / max_package_bytes 초과).
    {
        ThemePackageBundle bomb = valid_bundle;
        bomb.manifest.total_bytes = 512ULL * 1024ULL * 1024ULL;
        ResourceCompileOptions tight{};
        tight.max_entry_bytes = 64u;
        tight.max_total_bytes = 128u;
        std::string big_payload(256, 'A');
        const bool ok = !loadThemeFromPackageBundle(bomb, mgr, 32ULL * 1024ULL * 1024ULL) &&
                        !ResourceCompiler::compileFromSources(
                            {{"images/bomb.png", ResourceAssetKind::image, toBytes(big_payload), ""}}, tight);
        expect(ok, "V9: Resource size / decompression bomb blocked");
        if (ok) ++blocked_vectors;
    }

    // V10. 악성 셰이더 / 스크립트 / 외부 원격 URL 주입.
    {
        ThemePackageBundle bad_shader = valid_bundle;
        bad_shader.tokens_gcss = ":root { --material-kind: solid; /* @shader hlsl: main() */ }";
        ThemePackageBundle bad_url = valid_bundle;
        bad_url.tokens_gcss = ":root { --bg: url(http://evil.example/payload.bin); }";

        const bool ok = !loadThemeFromPackageBundle(bad_shader, mgr) &&
                        !loadThemeFromPackageBundle(bad_url, mgr) &&
                        !ResourceCompiler::compileFromSources({{"views/xss.gxml", ResourceAssetKind::gxml, toBytes("<Window><script>alert(1)</script></Window>"), ""}}) &&
                        !ResourceCompiler::compileFromSources({{"materials/evil.gcss", ResourceAssetKind::material, toBytes("Panel { shader-code: \"spirv:deadbeef\"; }"), ""}});
        expect(ok, "V10: Malicious shader / script / remote URL injection blocked");
        if (ok) ++blocked_vectors;
    }

    // V11. 체크섬 변조 (GUIT / GURC / GUIA 1-bit flip).
    {
        auto guit = compileThemeToBinaryAot(base_theme).value();
        guit[guit.size() / 2] ^= 0x01u;
        auto gurc_b = ResourceCompiler::compileFromSources({{"views/m.gxml", ResourceAssetKind::gxml, toBytes("<Panel/>"), ""}}).value();
        auto gurc = ResourceCompiler::serializeAot(gurc_b).value();
        gurc.back() ^= 0x01u;
        auto guia = compileGxmlGcssToAot("<Panel/>", "Panel { opacity: 0.9; }").value();
        guia.back() ^= std::byte{0x01};
        const bool ok = !loadThemeFromBinaryAot(guit) &&
                        !ResourceCompiler::deserializeAot(gurc) &&
                        !loadGxmlGcssFromAot(guia);
        expect(ok, "V11: Single-bit checksum tampering blocked across GUIT/GURC/GUIA");
        if (ok) ++blocked_vectors;
    }

    // V12. 잘못된 매직 헤더 및 미지원 포맷 버전.
    {
        auto guit = compileThemeToBinaryAot(base_theme).value();
        auto bad_v = guit; bad_v[4] = 99u;
        auto bad_m = guit; bad_m[0] = 'Z';
        const bool ok = !loadThemeFromBinaryAot(bad_v) && !loadThemeFromBinaryAot(bad_m);
        expect(ok, "V12: Invalid magic & unsupported version blocked");
        if (ok) ++blocked_vectors;
    }

    // V13. 절단(Truncation) 및 Trailing Garbage.
    {
        auto guit = compileThemeToBinaryAot(base_theme).value();
        auto trunc_ok = !loadThemeFromBinaryAot(std::span<const std::uint8_t>(guit.data(), guit.size() - 5));
        auto trail = guit;
        trail.push_back(0xDEu);
        writeHeaderChecksum(trail);
        const bool ok = trunc_ok && !loadThemeFromBinaryAot(trail);
        expect(ok, "V13: Binary truncation & trailing garbage blocked");
        if (ok) ++blocked_vectors;
    }

    // V14. 잘못된 Enum 범위 (ThemeVariant=99, ResourceAssetKind=99).
    {
        auto guit = compileThemeToBinaryAot(base_theme).value();
        // variant TLV 태그(0x05, 0x00, len=1) 찾아 값을 99로 변조 후 체크섬 재계산.
        for (std::size_t i = 20; i + 7 <= guit.size(); ++i) {
            if (guit[i] == 0x05u && guit[i + 1] == 0x00u && guit[i + 2] == 0x01u &&
                guit[i + 3] == 0x00u && guit[i + 4] == 0x00u && guit[i + 5] == 0x00u) {
                guit[i + 6] = 99u;
                break;
            }
        }
        writeHeaderChecksum(guit);
        const bool ok = !loadThemeFromBinaryAot(guit);
        expect(ok, "V14: Out-of-range enum value blocked");
        if (ok) ++blocked_vectors;
    }

    // V15. 중복 논리 경로 / 무효 C++ 심볼 코드 주입.
    {
        auto dup = ResourceCompiler::compileFromSources({
            {"views/a.gxml", ResourceAssetKind::gxml, toBytes("<Panel/>"), ""},
            {"views/a.gxml", ResourceAssetKind::gxml, toBytes("<Button/>"), ""},
        });
        auto gurc_b = ResourceCompiler::compileFromSources({{"views/a.gxml", ResourceAssetKind::gxml, toBytes("<Panel/>"), ""}}).value();
        auto bad_sym = ResourceCompiler::emitEmbeddedCppHeader(gurc_b, "x; system(\"calc\"); //");
        const bool ok = !dup && !bad_sym;
        expect(ok, "V15: Duplicate logical path & C++ symbol code injection blocked");
        if (ok) ++blocked_vectors;
    }

    expect(blocked_vectors == 15, "All 15/15 security attack vectors blocked");

    // =========================================================================
    // Part B: 결정적 바이너리/텍스트 퍼징 (총 5,500회, 0 크래시 · 0 ASan 오류).
    // =========================================================================
    std::mt19937_64 rng(0x50303034ULL);
    const auto seed_guit = compileThemeToBinaryAot(base_theme).value();
    const auto seed_gurc_bundle = ResourceCompiler::compileFromSources({
        {"views/main.gxml", ResourceAssetKind::gxml, toBytes("<Window><Button id=\"b1\"/></Window>"), ""},
        {"styles/app.gcss", ResourceAssetKind::gcss, toBytes("Button { background: #223344; }"), ""},
    }).value();
    const auto seed_gurc = ResourceCompiler::serializeAot(seed_gurc_bundle).value();
    const auto seed_guia = compileGxmlGcssToAot("<Window><Panel/></Window>", "Panel { opacity: 0.8; }").value();

    std::size_t total_fuzz_iters = 0;

    // 1) GUIT v2 퍼징 2,000회.
    for (int i = 0; i < 2000; ++i) {
        std::vector<std::uint8_t> buf;
        if (i % 3 == 0) {
            const std::size_t len = rng() % 512;
            buf.resize(len);
            for (auto& b : buf) b = static_cast<std::uint8_t>(rng() & 0xFFu);
        } else {
            buf = seed_guit;
            const int muts = 1 + static_cast<int>(rng() % 6);
            for (int m = 0; m < muts; ++m) {
                if (!buf.empty()) buf[rng() % buf.size()] ^= static_cast<std::uint8_t>(1u << (rng() % 8));
            }
            if (i % 4 == 0 && buf.size() > 16) writeHeaderChecksum(buf);
            if (i % 5 == 0 && !buf.empty()) buf.resize(rng() % buf.size());
        }
        (void)loadThemeFromBinaryAot(buf);
        ++total_fuzz_iters;
    }

    // 2) GURC v1 퍼징 2,000회.
    for (int i = 0; i < 2000; ++i) {
        std::vector<std::uint8_t> buf;
        if (i % 3 == 0) {
            const std::size_t len = rng() % 512;
            buf.resize(len);
            for (auto& b : buf) b = static_cast<std::uint8_t>(rng() & 0xFFu);
        } else {
            buf = seed_gurc;
            const int muts = 1 + static_cast<int>(rng() % 6);
            for (int m = 0; m < muts; ++m) {
                if (!buf.empty()) buf[rng() % buf.size()] = static_cast<std::uint8_t>(rng() & 0xFFu);
            }
            if (i % 4 == 0 && buf.size() > 16) writeHeaderChecksum(buf);
            if (i % 5 == 0 && !buf.empty()) buf.resize(rng() % buf.size());
        }
        (void)ResourceCompiler::deserializeAot(buf);
        ++total_fuzz_iters;
    }

    // 3) GUIA v1 & GXML/GCSS 파서 퍼징 1,000회.
    for (int i = 0; i < 1000; ++i) {
        if (i < 500) {
            auto buf = seed_guia;
            if (!buf.empty()) buf[rng() % buf.size()] ^= static_cast<std::byte>(rng() & 0xFFu);
            if (i % 3 == 0 && !buf.empty()) buf.resize(rng() % buf.size());
            (void)loadGxmlGcssFromAot(buf);
        } else {
            static constexpr std::string_view kAlphabet = "<>/=\"'{}();:.-_#0123456789abcdefWindowPanelButton ";
            const std::size_t len = rng() % 128;
            std::string gxml(len, ' ');
            std::string gcss(len, ' ');
            for (std::size_t k = 0; k < len; ++k) {
                gxml[k] = kAlphabet[rng() % kAlphabet.size()];
                gcss[k] = kAlphabet[rng() % kAlphabet.size()];
            }
            (void)parseGxmlGcssRuntime(gxml, gcss);
        }
        ++total_fuzz_iters;
    }

    // 4) ThemePackageBundle GCSS 퍼징 500회.
    for (int i = 0; i < 500; ++i) {
        ThemePackageBundle fz = valid_bundle;
        const std::size_t len = rng() % 160;
        fz.tokens_gcss.resize(len);
        for (std::size_t k = 0; k < len; ++k) {
            fz.tokens_gcss[k] = static_cast<char>(rng() & 0xFFu);
        }
        (void)loadThemeFromPackageBundle(fz, mgr);
        ++total_fuzz_iters;
    }

    expect(total_fuzz_iters == 5500u, "Completed 5,500 deterministic fuzz iterations with 0 crashes");

    if (g_failures == 0) {
        std::cout << "core_package_security_fuzz_contracts PASS (blocked_vectors=" << blocked_vectors
                  << "/15, fuzz_iterations=" << total_fuzz_iters << ", crashes=0)\n";
        return 0;
    }
    std::cerr << "core_package_security_fuzz_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}
