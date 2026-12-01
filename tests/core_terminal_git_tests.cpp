#include <graphics-ui/core/terminal_git.hpp>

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

int testTerminalLifecycleAndUnicode() {
    using namespace graphics_ui::core;

    auto term_res = TerminalSessionModel::create();
    CHECK(term_res.has_value());
    auto& term = **term_res;

    CHECK(term.state() == TerminalState::idle);
    CHECK(term.startSession("bad", "") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(term.startSession("bad", "\xFF\xFE") == std::unexpected(ErrorCode::invalid_argument));

    const auto sid1 = term.startSession("Build Shell", "pwsh -NoLogo", "D:/source/GraphicsUI");
    CHECK(sid1.has_value() && *sid1 == 1);
    CHECK(term.state() == TerminalState::running);
    CHECK(term.startSession("dup", "cmd") == std::unexpected(ErrorCode::busy));

    // UTF-8 한글 + 이모지 + CRLF + 청크 경계 분할 테스트
    CHECK(term.appendOutput(*sid1, TerminalStream::stdout_stream, "\xed\x95\x9c\xea\xb8\x80 "));
    CHECK(term.appendOutput(*sid1, TerminalStream::stderr_stream, "warn: \xf0\x9f\x9a\x80\r\n"));
    CHECK(term.appendOutput(*sid1, TerminalStream::stdout_stream, "OK\r\npartial-tail"));
    // 잘못된 UTF-8 청크는 거부되고 기존 버퍼가 유지되어야 한다.
    CHECK(term.appendOutput(*sid1, TerminalStream::stdout_stream, "\xC0\xAF") ==
          std::unexpected(ErrorCode::invalid_argument));

    CHECK(term.lines().size() == 2);
    CHECK(term.lines()[0].stream == TerminalStream::stderr_stream);
    CHECK(term.lines()[0].text == "warn: \xf0\x9f\x9a\x80");
    CHECK(term.lines()[1].stream == TerminalStream::stdout_stream);
    CHECK(term.lines()[1].text == "\xed\x95\x9c\xea\xb8\x80 OK");

    // 입력 적재 및 소비
    CHECK(term.enqueueInput(*sid1, "echo \xed\x95\x9c\n", true));
    CHECK(term.enqueueInput(*sid1, "\xED\xA0\x80", true) == std::unexpected(ErrorCode::invalid_argument));
    const auto inputs = term.takePendingInputs(*sid1);
    CHECK(inputs.has_value() && inputs->size() == 1 && (*inputs)[0] == "echo \xed\x95\x9c\n");
    CHECK(term.lines().back().stream == TerminalStream::stdin_echo);
    CHECK(term.lines().back().text == "echo \xed\x95\x9c");

    // 오래된 session_id 거부
    CHECK(term.appendOutput(*sid1 + 99, TerminalStream::stdout_stream, "x") ==
          std::unexpected(ErrorCode::stale_handle));

    // 취소 -> 종료 시 미완성 줄(partial-tail) 플러시
    CHECK(term.requestCancel(*sid1));
    CHECK(term.state() == TerminalState::closing);
    CHECK(term.enqueueInput(*sid1, "late\n") == std::unexpected(ErrorCode::closed));
    const auto sum1 = term.finishSession(*sid1, 130);
    CHECK(sum1.has_value());
    CHECK(sum1->state == TerminalState::exited);
    CHECK(sum1->exit_code == std::optional<std::int32_t>{130});
    CHECK(term.lines().back().stream == TerminalStream::stdout_stream);
    CHECK(term.lines().back().text == "partial-tail");
    CHECK(term.appendOutput(*sid1, TerminalStream::stdout_stream, "after") ==
          std::unexpected(ErrorCode::closed));

    // 도구 부재 보고 경로
    const auto sid2 = term.startSession("Missing", "nonexistent-shell");
    CHECK(sid2.has_value() && *sid2 == 2);
    CHECK(term.reportToolMissing(*sid2, "shell binary not found"));
    CHECK(term.state() == TerminalState::failed);
    CHECK(term.summary().tool_missing);
    CHECK(term.summary().error_detail == "shell binary not found");

    // 타 스레드 호출 거부
    ErrorCode thread_err = ErrorCode::invalid_argument;
    std::thread worker([&]() {
        const auto res = term.clearScrollback();
        if (!res) thread_err = res.error();
    });
    worker.join();
    CHECK(thread_err == ErrorCode::wrong_thread);

    CHECK(term.clearScrollback());
    CHECK(term.lines().empty());
    return 0;
}

int testGitStatusDiffAndExplicitWorkflow() {
    using namespace graphics_ui::core;

    auto git_res = GitWorkspaceModel::create();
    CHECK(git_res.has_value());
    auto& git = **git_res;

    CHECK(git.statusRevision() == 0);
    CHECK(git.mutationCount() == 0);
    CHECK(!git.pendingProposal().has_value());

    const std::string porcelain =
        "M  src/staged.cpp\n"
        " M src/unstaged.cpp\n"
        "MM src/both.cpp\n"
        "R  src/old.cpp -> src/new.cpp\n"
        "?? docs/new_note.md\n";
    const auto rev1 = git.loadStatusPorcelain("main", porcelain);
    CHECK(rev1.has_value() && *rev1 == 1);
    CHECK(git.branchName() == "main");
    CHECK(git.mutationCount() == 0); // 읽기만으로는 암묵적 변경 0
    CHECK(!git.pendingProposal().has_value());
    CHECK(!git.hasConflicts());
    CHECK(git.entries().size() == 5);
    CHECK(git.stagedEntries().size() == 3);    // staged.cpp, both.cpp, new.cpp
    CHECK(git.unstagedEntries().size() == 2);  // unstaged.cpp, both.cpp
    CHECK(git.untrackedEntries().size() == 1); // new_note.md
    CHECK(git.entries()[3].orig_path == std::optional<std::string>{"src/old.cpp"});
    CHECK(git.entries()[3].path == "src/new.cpp");

    // 잘못된 porcelain 입력 시 이전 상태/revision 완전 보존
    CHECK(git.loadStatusPorcelain("broken", "Z") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(git.loadStatusPorcelain("broken", "\xFF\xFE") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(git.statusRevision() == 1);
    CHECK(git.branchName() == "main");
    CHECK(git.entries().size() == 5);

    // Unified diff 파싱 검증
    const std::string diff_text =
        "diff --git a/src/unstaged.cpp b/src/unstaged.cpp\n"
        "--- a/src/unstaged.cpp\n"
        "+++ b/src/unstaged.cpp\n"
        "@@ -10,3 +10,4 @@ int foo() {\n"
        " int a = 1;\n"
        "-int b = 2;\n"
        "+int b = 3;\n"
        "+int c = 4;\n";
    CHECK(git.loadUnifiedDiff("src/unstaged.cpp", diff_text));
    CHECK(git.activeDiffPath() == "src/unstaged.cpp");
    CHECK(git.activeDiffLines().size() == 8);
    CHECK(git.activeDiffLines()[3].kind == GitDiffLineKind::hunk_header);
    CHECK(git.activeDiffLines()[4].kind == GitDiffLineKind::context && git.activeDiffLines()[4].old_line == 10 &&
          git.activeDiffLines()[4].new_line == 10);
    CHECK(git.activeDiffLines()[5].kind == GitDiffLineKind::removed && git.activeDiffLines()[5].old_line == 11);
    CHECK(git.activeDiffLines()[6].kind == GitDiffLineKind::added && git.activeDiffLines()[6].new_line == 11);
    CHECK(git.activeDiffLines()[7].kind == GitDiffLineKind::added && git.activeDiffLines()[7].new_line == 12);

    // 부정 케이스: stale revision, 미존재 경로, 이미 staged 경로 stage, unstaged 경로 unstage, 빈 커밋 메시지
    CHECK(git.proposeStage(0, {"src/unstaged.cpp"}) == std::unexpected(ErrorCode::stale_handle));
    CHECK(git.proposeStage(*rev1, {"src/missing.cpp"}) == std::unexpected(ErrorCode::invalid_argument));
    CHECK(git.proposeStage(*rev1, {"src/staged.cpp"}) == std::unexpected(ErrorCode::invalid_argument));
    CHECK(git.proposeUnstage(*rev1, {"src/unstaged.cpp"}) == std::unexpected(ErrorCode::invalid_argument));
    CHECK(git.proposeCommit(*rev1, "   \t ") == std::unexpected(ErrorCode::invalid_argument));

    // 명시적 stage 프로포절 -> 중복 busy 거부 -> 실패 확정 시 mutationCount 불변
    const auto p_stage = git.proposeStage(*rev1, {"src/unstaged.cpp", "docs/new_note.md"});
    CHECK(p_stage.has_value() && p_stage->kind == GitActionKind::stage);
    CHECK(git.pendingProposal().has_value());
    CHECK(git.proposeUnstage(*rev1, {"src/staged.cpp"}) == std::unexpected(ErrorCode::busy));
    CHECK(git.confirmAction(p_stage->proposal_id + 1, true, "wrong") == std::unexpected(ErrorCode::stale_handle));
    CHECK(git.confirmAction(p_stage->proposal_id, false, "index.lock exists"));
    CHECK(git.mutationCount() == 0);
    CHECK(!git.pendingProposal().has_value());

    // 명시적 commit 프로포절 -> 취소 -> 재제안 -> 성공 확정
    const auto p_cancel = git.proposeCommit(*rev1, "feat: add sample");
    CHECK(p_cancel.has_value());
    CHECK(git.cancelProposal(p_cancel->proposal_id));
    CHECK(!git.pendingProposal().has_value());

    const auto p_commit = git.proposeCommit(*rev1, "feat: \xed\x95\x9c\xea\xb8\x80 commit");
    CHECK(p_commit.has_value() && p_commit->kind == GitActionKind::commit && p_commit->paths.size() == 3);
    CHECK(git.confirmAction(p_commit->proposal_id, true, "committed abc1234"));
    CHECK(git.mutationCount() == 1);
    CHECK(git.lastActionSummary() == "committed abc1234");

    // 충돌 상태에서는 commit 거부
    const auto rev2 = git.loadStatusPorcelain("main", "UU src/conflict.cpp\nM  src/staged.cpp\n");
    CHECK(rev2.has_value() && *rev2 == 2);
    CHECK(git.hasConflicts());
    CHECK(git.proposeCommit(*rev2, "blocked by conflict") == std::unexpected(ErrorCode::evaluation_failed));

    // git 도구 미가용 시 모든 변경 프로포절 거부
    CHECK(git.setToolAvailable(false, "git not found in PATH"));
    CHECK(!git.toolAvailable());
    CHECK(git.proposeStage(*rev2, {"src/conflict.cpp"}) == std::unexpected(ErrorCode::evaluation_failed));

    // 타 스레드 호출 거부
    ErrorCode thread_err = ErrorCode::invalid_argument;
    std::thread worker([&]() {
        const auto res = git.setToolAvailable(true, "git 2.47");
        if (!res) thread_err = res.error();
    });
    worker.join();
    CHECK(thread_err == ErrorCode::wrong_thread);

    return 0;
}

} // namespace

int main() {
    if (testTerminalLifecycleAndUnicode() != 0) return 1;
    if (testGitStatusDiffAndExplicitWorkflow() != 0) return 1;
    std::cout << "core_terminal_git_contracts PASS\n";
    return 0;
}
