#include <graphics-ui/core/ide_workspace.hpp>

#include <iostream>
#include <thread>
#include <unordered_map>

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

int testProjectLifecycleAndRecentProjects() {
    auto shell_res = IdeWorkspaceShell::create();
    CHECK(shell_res.has_value());
    auto& shell = **shell_res;

    CHECK(shell.mode() == IdeShellMode::start_screen);
    CHECK(!shell.activeProject().has_value());
    CHECK(shell.recentProjects().empty());

    // 잘못된 프로젝트 사양 거부
    CHECK(shell.openProject({"", "/proj", {}}) == std::unexpected(ErrorCode::invalid_argument));
    CHECK(shell.openProject({"App", "", {}}) == std::unexpected(ErrorCode::invalid_argument));

    // 프로젝트 A 오픈
    IdeProjectSpec proj_a{
        "SampleApp",
        "/workspaces/sample-app",
        {
            {"CMakeLists.txt", false, IdeDocumentLanguage::cmake},
            {"src/main.cpp", false, IdeDocumentLanguage::cpp},
            {"ui/main.gxml", false, IdeDocumentLanguage::gxml},
        },
    };
    const auto opened_a = shell.openProject(proj_a);
    CHECK(opened_a.has_value() && opened_a->allowed);
    CHECK(shell.mode() == IdeShellMode::workspace);
    CHECK(shell.activeProject() == std::optional<IdeRecentProject>({"SampleApp", "/workspaces/sample-app"}));
    CHECK(shell.recentProjects().size() == 1);

    // 파일 추가 및 언어 추론
    CHECK(shell.addProjectFile({"ui/theme.gcss", false, IdeDocumentLanguage::plain_text}).has_value());
    CHECK(shell.projectFiles().back().language == IdeDocumentLanguage::gcss);
    CHECK(shell.addProjectFile({"ui/theme.gcss", false, IdeDocumentLanguage::gcss}) ==
          std::unexpected(ErrorCode::invalid_argument));

    // 프로젝트 B 오픈 후 프로젝트 A 재오픈 -> 최근 프로젝트 LRU 최상단 이동(중복 없음)
    CHECK(shell.openProject({"SecondApp", "/workspaces/second", {}})->allowed);
    CHECK(shell.recentProjects().size() == 2);
    CHECK(shell.recentProjects()[0].name == "SecondApp");

    CHECK(shell.openProject(proj_a)->allowed);
    CHECK(shell.recentProjects().size() == 2);
    CHECK(shell.recentProjects()[0].name == "SampleApp");
    CHECK(shell.recentProjects()[1].name == "SecondApp");

    return 0;
}

int testMultiUtf8DocsRefusedSaveAndCloseExitGuards() {
    auto shell_res = IdeWorkspaceShell::create();
    CHECK(shell_res.has_value());
    auto& shell = **shell_res;

    CHECK(shell.openProject({"Demo", "/demo", {}})->allowed);

    const auto tab_cpp = shell.openDocument("src/main.cpp", "int main() {\n  return 0;\n}\n");
    const auto tab_gxml = shell.openDocument("ui/view.gxml", "<Window id=\"root\" text=\"\xed\x95\x9c\xea\xb8\x80\" />");
    CHECK(tab_cpp.has_value() && tab_gxml.has_value());
    CHECK(*tab_cpp != *tab_gxml);
    CHECK(shell.documentInfo(*tab_cpp)->language == IdeDocumentLanguage::cpp);
    CHECK(shell.documentInfo(*tab_gxml)->language == IdeDocumentLanguage::gxml);

    // 동일 경로 재오픈 시 중복 탭 없이 기존 탭 활성화
    const auto reopened = shell.openDocument("src/main.cpp", "ignored");
    CHECK(reopened.has_value() && *reopened == *tab_cpp);
    CHECK(shell.openDocuments()->size() == 2);
    const auto active = shell.activeDocument();
    CHECK(active.has_value() && *active == std::optional<TabId>(*tab_cpp));

    // 버전형 편집 -> dirty 표시, 오래된 revision 편집은 stale_handle 거부
    const auto edit1 = shell.editDocument(*tab_cpp, 0, TextDocumentEdit{0, 0, "// header\n"});
    CHECK(edit1.has_value() && edit1->revision == 1);
    CHECK(shell.documentInfo(*tab_cpp)->dirty);
    CHECK(shell.editDocument(*tab_cpp, 0, TextDocumentEdit{0, 0, "x"}) ==
          std::unexpected(ErrorCode::stale_handle));

    // UTF-8 GXML 문서도 편집
    const auto edit2 = shell.editDocument(*tab_gxml, 0, TextDocumentEdit{0, 0, "<!-- v1 -->"});
    CHECK(edit2.has_value() && shell.documentInfo(*tab_gxml)->dirty);

    // 미저장 문서 닫기/프로젝트 닫기/종료 요청 거부(force=false)
    const auto deny_doc = shell.requestCloseDocument(*tab_cpp, false);
    CHECK(deny_doc.has_value() && !deny_doc->allowed && deny_doc->unsaved_tabs == std::vector<TabId>{*tab_cpp});
    const auto deny_exit = shell.requestExit(false);
    CHECK(deny_exit.has_value() && !deny_exit->allowed && deny_exit->unsaved_tabs.size() == 2);
    CHECK(shell.mode() == IdeShellMode::workspace);

    // 저장 거부(refused save): 호스트 저장 콜백 실패 시 dirty 상태와 문서 내용 보존
    const auto refused = shell.saveDocument(*tab_cpp, [](std::string_view, std::string_view) -> Result<void> {
        return std::unexpected(ErrorCode::evaluation_failed);
    });
    CHECK(refused == std::unexpected(ErrorCode::evaluation_failed));
    CHECK(shell.documentInfo(*tab_cpp)->dirty);
    CHECK(shell.documentText(*tab_cpp)->starts_with("// header\n"));

    // 정상 saveAll -> 호스트 버퍼에 UTF-8 기록 및 dirty 해제
    std::unordered_map<std::string, std::string> saved_files;
    CHECK(shell.saveAll([&](std::string_view path, std::string_view content) -> Result<void> {
        saved_files[std::string(path)] = std::string(content);
        return {};
    }).has_value());
    CHECK(saved_files.size() == 2);
    CHECK(!shell.documentInfo(*tab_cpp)->dirty);
    CHECK(!shell.documentInfo(*tab_gxml)->dirty);

    // 저장 완료 후에는 force=false로도 문서 닫기·종료 허용
    const auto close_ok = shell.requestCloseDocument(*tab_cpp, false);
    CHECK(close_ok.has_value() && close_ok->allowed);
    CHECK(shell.documentInfo(*tab_cpp) == std::unexpected(ErrorCode::stale_handle));

    const auto exit_ok = shell.requestExit(false);
    CHECK(exit_ok.has_value() && exit_ok->allowed);
    CHECK(shell.mode() == IdeShellMode::start_screen);
    CHECK(shell.openDocuments()->empty());

    return 0;
}

int testDockPersistenceAndThreadGuard() {
    auto shell_res = IdeWorkspaceShell::create();
    CHECK(shell_res.has_value());
    auto& shell = **shell_res;

    const auto saved_dock = shell.saveDockState();
    CHECK(saved_dock.has_value() && !saved_dock->empty());

    // 손상된 바이트 복원 거부
    auto corrupted = *saved_dock;
    corrupted[0] = static_cast<std::byte>(0xFF);
    CHECK(!shell.restoreDockState(corrupted).has_value());

    // 정상 바이트 복원 통과
    CHECK(shell.restoreDockState(*saved_dock).has_value());

    // 소유 스레드 외 접근 거부
    ErrorCode thread_err = ErrorCode::invalid_argument;
    std::thread worker([&]() {
        const auto r = shell.openDocuments();
        if (!r) thread_err = r.error();
    });
    worker.join();
    CHECK(thread_err == ErrorCode::wrong_thread);

    return 0;
}

} // namespace

int main() {
    if (testProjectLifecycleAndRecentProjects() != 0) return 1;
    if (testMultiUtf8DocsRefusedSaveAndCloseExitGuards() != 0) return 1;
    if (testDockPersistenceAndThreadGuard() != 0) return 1;
    std::cout << "core_ide_workspace_contracts: PASS\n";
    return 0;
}
