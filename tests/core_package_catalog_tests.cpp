#include <graphics-ui/core/package_catalog.hpp>

#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

int fail(const char* expr, int line) {
    std::cerr << "FAIL at line " << line << ": " << expr << "\n";
    return 1;
}

#define CHECK(...) do { if (!(__VA_ARGS__)) return fail(#__VA_ARGS__, __LINE__); } while (false)

int testSemVerAndCatalogContracts() {
    using namespace graphics_ui::core;

    const auto v001 = parseSemVer("0.0.1");
    CHECK(v001.has_value() && *v001 == SemVer{0, 0, 1});
    CHECK(parseSemVer("1.2") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(parseSemVer("1.2.x") == std::unexpected(ErrorCode::invalid_argument));

    auto cat_res = PackageCatalogModel::create(SemVer{0, 0, 1});
    CHECK(cat_res.has_value());
    auto& cat = **cat_res;

    // 1. 오프라인 프로젝트 템플릿 등록 (경로 순회 차단 및 {{PROJECT_NAME}} 치환 검증)
    PackageManifest bad_tpl;
    bad_tpl.id = "bad.tpl";
    bad_tpl.name = "Bad Template";
    bad_tpl.version = {0, 1, 0};
    bad_tpl.kind = PackageKind::project_template;
    bad_tpl.min_core_version = {0, 0, 1};
    bad_tpl.template_files = {{"../escape.txt", "boom"}};
    CHECK(cat.discoverPackage(bad_tpl, PackageTrustState::trusted_offline) ==
          std::unexpected(ErrorCode::invalid_argument));

    PackageManifest app_tpl;
    app_tpl.id = "com.graphicsui.template.app";
    app_tpl.name = "Core App Template";
    app_tpl.version = {0, 1, 0};
    app_tpl.kind = PackageKind::project_template;
    app_tpl.min_core_version = {0, 0, 1};
    app_tpl.max_core_version = SemVer{0, 1, 0};
    app_tpl.template_files = {
        {"CMakeLists.txt", "project({{PROJECT_NAME}} LANGUAGES CXX)\n"},
        {"src/{{PROJECT_NAME}}_main.cpp", "int main() { return 0; }\n"},
    };
    CHECK(cat.discoverPackage(app_tpl, PackageTrustState::trusted_offline));
    CHECK(cat.findPackage("com.graphicsui.template.app") != nullptr);
    CHECK(!cat.findPackage("com.graphicsui.template.app")->activated); // 발견 시 자동 활성화 금지

    // 잘못된 프로젝트명 거부 & 정상 오프라인 생성 검증
    CHECK(cat.instantiateOfflineTemplate("com.graphicsui.template.app", "../evil") ==
          std::unexpected(ErrorCode::invalid_argument));
    const auto files = cat.instantiateOfflineTemplate("com.graphicsui.template.app", "MySampleApp");
    CHECK(files.has_value() && files->size() == 2);
    CHECK((*files)[0].relative_path == "CMakeLists.txt");
    CHECK((*files)[0].content == "project(MySampleApp LANGUAGES CXX)\n");
    CHECK((*files)[1].relative_path == "src/MySampleApp_main.cpp");

    // 2. 암묵적 네이티브 코드 신뢰 차단 & 명시적 opt-in 활성화
    PackageManifest native_ext;
    native_ext.id = "com.vendor.native_ext";
    native_ext.name = "Native Helper Extension";
    native_ext.version = {1, 0, 0};
    native_ext.kind = PackageKind::ide_extension;
    native_ext.min_core_version = {0, 0, 1};
    native_ext.contains_native_code = true;
    // trusted_offline을 요청해도 contains_native_code이면 반드시 untrusted로 강등되어야 한다.
    CHECK(cat.discoverPackage(native_ext, PackageTrustState::trusted_offline));
    CHECK(cat.findPackage("com.vendor.native_ext")->trust == PackageTrustState::untrusted);
    CHECK(cat.activatePackage("com.vendor.native_ext") == std::unexpected(ErrorCode::evaluation_failed));
    CHECK(cat.grantTrust("com.vendor.native_ext", false) == std::unexpected(ErrorCode::evaluation_failed));
    CHECK(cat.grantTrust("com.vendor.native_ext", true));
    CHECK(cat.activatePackage("com.vendor.native_ext"));
    CHECK(cat.findPackage("com.vendor.native_ext")->activated);

    // 3. 호환성 버전 불일치 실패
    PackageManifest future_pkg;
    future_pkg.id = "com.graphicsui.future";
    future_pkg.name = "Future Controls";
    future_pkg.version = {2, 0, 0};
    future_pkg.kind = PackageKind::component_library;
    future_pkg.min_core_version = {1, 0, 0};
    CHECK(cat.discoverPackage(future_pkg, PackageTrustState::trusted_offline));
    CHECK(!cat.findPackage("com.graphicsui.future")->compatible);
    CHECK(cat.activatePackage("com.graphicsui.future") == std::unexpected(ErrorCode::evaluation_failed));
    CHECK(!cat.lastFailureReason().empty());

    // 4. 의존성 활성화 순서·busy 비활성화 보호·순환 의존성 검출
    PackageManifest dep_child;
    dep_child.id = "pkg.child";
    dep_child.name = "Child";
    dep_child.version = {0, 1, 0};
    dep_child.kind = PackageKind::component_library;
    dep_child.min_core_version = {0, 0, 1};
    dep_child.dependencies = {"com.vendor.native_ext"};
    CHECK(cat.discoverPackage(dep_child, PackageTrustState::trusted_offline));
    CHECK(cat.activatePackage("pkg.child"));
    // pkg.child가 활성 중이므로 com.vendor.native_ext 비활성화는 busy 거부
    CHECK(cat.deactivatePackage("com.vendor.native_ext") == std::unexpected(ErrorCode::busy));
    CHECK(cat.deactivatePackage("pkg.child"));
    CHECK(cat.deactivatePackage("com.vendor.native_ext"));

    PackageManifest cyc_a{"cyc.a", "A", {0, 1, 0}, PackageKind::ide_extension, {0, 0, 1}, std::nullopt, false, {"cyc.b"}, {}};
    PackageManifest cyc_b{"cyc.b", "B", {0, 1, 0}, PackageKind::ide_extension, {0, 0, 1}, std::nullopt, false, {"cyc.a"}, {}};
    CHECK(cat.discoverPackage(cyc_a, PackageTrustState::trusted_offline));
    CHECK(cat.discoverPackage(cyc_b, PackageTrustState::trusted_offline));
    CHECK(cat.activatePackage("cyc.a") == std::unexpected(ErrorCode::dependency_cycle));

    // 타 스레드 호출 거부
    ErrorCode thread_err = ErrorCode::invalid_argument;
    std::thread worker([&]() {
        const auto r = cat.activatePackage("com.graphicsui.template.app");
        if (!r) thread_err = r.error();
    });
    worker.join();
    CHECK(thread_err == ErrorCode::wrong_thread);
    return 0;
}

} // namespace

int main() {
    if (testSemVerAndCatalogContracts() != 0) return 1;
    std::cout << "core_package_catalog_contracts PASS\n";
    return 0;
}
