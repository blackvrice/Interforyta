#include <graphics-ui/core/workspace_index.hpp>

#include <iostream>
#include <thread>

using namespace graphics_ui::core;

namespace {

int fail(const char* expr, int line) {
    std::cerr << "FAIL: " << expr << " at line " << line << "\n";
    return 1;
}

#define CHECK(...)                                             \
    do {                                                       \
        if (!(__VA_ARGS__)) return fail(#__VA_ARGS__, __LINE__); \
    } while (false)

int testExcludedPathsAndExactSearch() {
    auto idx_res = WorkspaceIndex::create();
    CHECK(idx_res.has_value());
    auto& index = **idx_res;

    CHECK(index.isExcluded("out/build/gen.cpp"));
    CHECK(index.isExcluded("build/generated.hpp"));
    CHECK(index.isExcluded(".git/HEAD"));
    CHECK(!index.isExcluded("src/app.cpp"));

    // 제외 경로 파일은 인덱싱되지 않는다.
    const auto skip = index.upsertFile("out/generated.cpp", "class SecretGenerated {};");
    CHECK(skip.has_value() && !*skip);
    CHECK(index.fileCount() == 0);

    // 정상 소스 파일 등록
    CHECK(*index.upsertFile("src/engine.cpp",
        "// class IgnoredInComment {};\n"
        "struct ViewportConfig {\n"
        "  int width;\n"
        "};\n"
        "class RenderEngine {\n"
        "public:\n"
        "  int computeLayout(int x) const noexcept {\n"
        "    return x + 1;\n"
        "  }\n"
        "};\n"));
    CHECK(*index.upsertFile("src/main.cpp",
        "#include \"engine.hpp\"\n"
        "int main() {\n"
        "  RenderEngine engine;\n"
        "  return engine.computeLayout(41);\n"
        "}\n"));
    CHECK(*index.upsertFile("ui/app.gxml",
        "<Window id=\"root\">\n"
        "  <Resource id=\"res-accent\" type=\"color\" value=\"#1e88e5\" />\n"
        "  <Component id=\"header-card\"><Panel id=\"card-body\" /></Component>\n"
        "</Window>\n"));
    CHECK(*index.upsertFile("ui/theme.gcss",
        ":root {\n"
        "  --surface-bg: #10141c;\n"
        "  --accent-color: #38bdf8;\n"
        "}\n"));
    CHECK(index.fileCount() == 4);

    // 대소문자 구분 / whole_word 검색 및 버전 태깅 확인
    const auto ver = index.indexVersion();
    const auto exact = index.search({"RenderEngine", true, true, 100});
    CHECK(exact.has_value() && !exact->cancelled && !exact->truncated);
    CHECK(exact->index_version == ver);
    CHECK(exact->hits.size() == 2);
    CHECK(exact->hits[0].path == "src/engine.cpp" && exact->hits[0].line == 4);
    CHECK(exact->hits[1].path == "src/main.cpp" && exact->hits[1].line == 2);

    // 대소문자 무시 검색
    const auto ci = index.search({"renderengine", false, true, 100});
    CHECK(ci.has_value() && ci->hits.size() == 2);

    // max_hits 절단(truncation)
    const auto trunc = index.search({"RenderEngine", true, false, 1});
    CHECK(trunc.has_value() && trunc->truncated && trunc->hits.size() == 1);

    // 커스텀 제외 경로 추가 시 기존 파일도 즉시 제외된다.
    CHECK(*index.upsertFile("generated/temp.cpp", "RenderEngine tmp;"));
    CHECK(index.fileCount() == 5);
    CHECK(index.setExcludedPrefixes({"out/", "build/", "generated/"}).has_value());
    CHECK(index.fileCount() == 4);

    return 0;
}

int testSymbolsDefinitionsAndReplaceRaceSafety() {
    auto idx_res = WorkspaceIndex::create();
    CHECK(idx_res.has_value());
    auto& index = **idx_res;

    CHECK(*index.upsertFile("src/engine.cpp",
        "// class CommentedOut {};\n"
        "enum class BackendMode { d3d12, vulkan };\n"
        "class RenderEngine {\n"
        "  void renderFrame() noexcept {\n"
        "    const char* s = \"class InString {};\";\n"
        "    (void)s;\n"
        "  }\n"
        "};\n"));
    CHECK(*index.upsertFile("ui/app.gxml",
        "<Window id=\"main-win\">\n"
        "  <Resource id=\"res-primary\" type=\"color\" value=\"#ffffff\" />\n"
        "  <Template id=\"nav-item\"><Button id=\"nav-btn\" /></Template>\n"
        "</Window>\n"));
    CHECK(*index.upsertFile("ui/theme.gcss", ":root { --ink-main: #e2e8f0; }\n"));

    // C++ 주석/문자열 내부의 가짜 선언은 무시되고 실제 심볼만 추출되어야 한다.
    const auto fake_comment = index.findDefinitions("CommentedOut");
    CHECK(fake_comment.has_value() && fake_comment->symbols.empty());
    const auto fake_str = index.findDefinitions("InString");
    CHECK(fake_str.has_value() && fake_str->symbols.empty());

    const auto def_enum = index.findDefinitions("BackendMode");
    CHECK(def_enum.has_value() && def_enum->symbols.size() == 1 &&
          def_enum->symbols[0].kind == WorkspaceSymbolKind::type_decl && def_enum->symbols[0].line == 1);

    const auto def_fn = index.findDefinitions("renderFrame");
    CHECK(def_fn.has_value() && def_fn->symbols.size() == 1 &&
          def_fn->symbols[0].kind == WorkspaceSymbolKind::function_decl && def_fn->symbols[0].line == 3);

    const auto def_tpl = index.findDefinitions("nav-item");
    CHECK(def_tpl.has_value() && def_tpl->symbols.size() == 1 &&
          def_tpl->symbols[0].kind == WorkspaceSymbolKind::gxml_component);

    const auto def_tok = index.findDefinitions("--ink-main");
    CHECK(def_tok.has_value() && def_tok->symbols.size() == 1 &&
          def_tok->symbols[0].kind == WorkspaceSymbolKind::gcss_token);

    // 부분 문자열 심볼 검색
    const auto partial = index.findSymbols("render");
    CHECK(partial.has_value() && partial->symbols.size() == 2); // RenderEngine + renderFrame

    // 취소 토큰 검증
    WorkspaceCancelToken token;
    token.cancel();
    const auto cancelled_search = index.search({"RenderEngine", true, false, 100}, &token);
    CHECK(cancelled_search.has_value() && cancelled_search->cancelled && cancelled_search->hits.empty());
    const auto cancelled_sym = index.findSymbols("render", &token);
    CHECK(cancelled_sym.has_value() && cancelled_sym->cancelled);

    // 취소된 치환은 인덱스를 변경하지 않는다.
    const auto ver_before = index.indexVersion();
    const auto cancelled_rep = index.applyReplace(ver_before, {"RenderEngine", true, true, 100}, "GpuRenderer", &token);
    CHECK(cancelled_rep.has_value() && cancelled_rep->cancelled && index.indexVersion() == ver_before);

    // 변경 경합(stale expected_version) 거부
    CHECK(index.applyReplace(ver_before - 1, {"RenderEngine", true, true, 100}, "GpuRenderer") ==
          std::unexpected(ErrorCode::stale_handle));

    // 정상 원자적 치환 후 심볼 인덱스 자동 갱신 확인
    token.reset();
    const auto replaced = index.applyReplace(ver_before, {"RenderEngine", true, true, 100}, "GpuRenderer", &token);
    CHECK(replaced.has_value() && !replaced->cancelled && replaced->files_modified == 1 &&
          replaced->replacements_applied == 1 && replaced->new_index_version == ver_before + 1);
    CHECK(index.findDefinitions("RenderEngine")->symbols.empty());
    CHECK(index.findDefinitions("GpuRenderer")->symbols.size() == 1);

    return 0;
}

int testNegativeAndThreadGuards() {
    auto idx_res = WorkspaceIndex::create();
    CHECK(idx_res.has_value());
    auto& index = **idx_res;

    CHECK(index.search({"", true, false, 100}) == std::unexpected(ErrorCode::invalid_argument));
    CHECK(index.upsertFile("", "abc") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(index.upsertFile("src/bad.cpp", "\xFF\xFE") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(index.findDefinitions("") == std::unexpected(ErrorCode::invalid_argument));

    ErrorCode thread_err = ErrorCode::invalid_argument;
    std::thread worker([&]() {
        const auto r = index.findSymbols("x");
        if (!r) thread_err = r.error();
    });
    worker.join();
    CHECK(thread_err == ErrorCode::wrong_thread);
    return 0;
}

} // namespace

int main() {
    if (testExcludedPathsAndExactSearch() != 0) return 1;
    if (testSymbolsDefinitionsAndReplaceRaceSafety() != 0) return 1;
    if (testNegativeAndThreadGuards() != 0) return 1;
    std::cout << "core_workspace_index_contracts: PASS\n";
    return 0;
}
