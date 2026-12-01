#include <graphics-ui/core/debugger_dap.hpp>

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

int testDapFraming() {
    using namespace graphics_ui::core;

    DapFrameDecoder dec;
    const std::string f1 = encodeDapFrame("{\"seq\":1,\"type\":\"event\",\"event\":\"initialized\"}");
    const std::string f2 = encodeDapFrame("{\"seq\":2,\"type\":\"event\",\"event\":\"stopped\"}");
    const std::string combined = f1 + f2;

    // 1바이트씩 분할 수신 테스트
    std::vector<std::string> out;
    for (const char c : combined) {
        const auto res = dec.feed(std::string_view(&c, 1));
        CHECK(res.has_value());
        for (const auto& m : *res) out.push_back(m);
    }
    CHECK(out.size() == 2);
    CHECK(out[0] == "{\"seq\":1,\"type\":\"event\",\"event\":\"initialized\"}");
    CHECK(out[1] == "{\"seq\":2,\"type\":\"event\",\"event\":\"stopped\"}");
    CHECK(dec.bufferedBytes() == 0);

    // 잘못된 헤더/길이 및 크기 초과 거부
    CHECK(dec.feed("BadHeader\r\n\r\n") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(dec.feed("Content-Length: abc\r\n\r\n") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(dec.feed("Content-Length: 99999999\r\n\r\n") == std::unexpected(ErrorCode::limit_exceeded));
    CHECK(dec.bufferedBytes() == 0);
    return 0;
}

int testLaunchBreakpointStackWatchAndOwnership() {
    using namespace graphics_ui::core;

    auto dbg_res = DebugSessionModel::create();
    CHECK(dbg_res.has_value());
    auto& dbg = **dbg_res;

    CHECK(dbg.state() == DebugSessionState::idle);
    CHECK(dbg.beginLaunch("", "app.exe") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(dbg.beginAttach("lldb-dap", 0) == std::unexpected(ErrorCode::invalid_argument));

    // 중단점 및 워치 사전 등록
    const auto bp1 = dbg.addBreakpoint("src\\main.cpp", 42, "count > 3");
    CHECK(bp1.has_value());
    CHECK(dbg.addBreakpoint("src/main.cpp", 42) == std::unexpected(ErrorCode::invalid_argument)); // 정규화 중복 거부
    CHECK(dbg.addBreakpoint("src/main.cpp", 0) == std::unexpected(ErrorCode::invalid_argument));
    const auto w1 = dbg.addWatch("count + 1");
    CHECK(w1.has_value());
    CHECK(dbg.addWatch("   ") == std::unexpected(ErrorCode::invalid_argument));

    // 명시적 Launch (launched_owned 소유권)
    const auto sid1 = dbg.beginLaunch("lldb-dap", "out\\sample.exe", {"--smoke"});
    CHECK(sid1.has_value() && *sid1 == 1);
    CHECK(dbg.state() == DebugSessionState::initializing);
    CHECK(dbg.summary().ownership == DebugProcessOwnership::launched_owned);
    CHECK(dbg.beginLaunch("lldb-dap", "other.exe") == std::unexpected(ErrorCode::busy));

    CHECK(dbg.completeInitialize(*sid1));
    CHECK(dbg.state() == DebugSessionState::running);
    CHECK(dbg.setBreakpointVerified(*sid1, *bp1, true, 43));
    CHECK(dbg.breakpoints()[0].verified && dbg.breakpoints()[0].bound_line == 43);

    const auto init_frames = dbg.takeOutboundFrames(*sid1);
    CHECK(init_frames.has_value() && init_frames->size() == 4); // initialize, launch, setBreakpoints, configurationDone

    // 중단점 정지 -> 콜스택/프레임 선택/워치 평가
    const auto gen1 = dbg.reportStopped(
        *sid1,
        1001,
        "breakpoint",
        {
            DebugStackFrame{10, "main", "src/main.cpp", 43, 1},
            DebugStackFrame{11, "crt_start", "crt.cpp", 12, 1},
        });
    CHECK(gen1.has_value() && *gen1 == 1);
    CHECK(dbg.state() == DebugSessionState::paused);
    CHECK(dbg.summary().active_frame_id == std::optional<std::uint64_t>{10});
    CHECK(dbg.selectStackFrame(*sid1, *gen1, 11));
    CHECK(dbg.summary().active_frame_id == std::optional<std::uint64_t>{11});
    CHECK(dbg.selectStackFrame(*sid1, *gen1, 999) == std::unexpected(ErrorCode::invalid_argument));
    CHECK(dbg.updateWatchValue(*sid1, *gen1, *w1, "5", "int"));
    CHECK(dbg.watches()[0].value == std::optional<std::string>{"5"});

    // 스텝 진행 -> 이전 gen1의 지연 워치 응답은 stale_handle 거부
    CHECK(dbg.requestStep(*sid1, *gen1, DebugStepKind::step_over));
    CHECK(dbg.state() == DebugSessionState::running);
    CHECK(dbg.callStack().empty());
    CHECK(dbg.updateWatchValue(*sid1, *gen1, *w1, "stale", "int") == std::unexpected(ErrorCode::stale_handle));

    // launched_owned 종료는 terminate DAP 요청을 발급해야 한다
    CHECK(dbg.requestTerminate(*sid1));
    CHECK(dbg.state() == DebugSessionState::terminating);
    const auto term_frames = dbg.takeOutboundFrames(*sid1);
    CHECK(term_frames.has_value() && term_frames->size() == 2); // next + terminate
    CHECK(term_frames->back().find("\"command\":\"terminate\"") != std::string::npos);

    const auto fin1 = dbg.finishSession(*sid1, 0);
    CHECK(fin1.has_value() && fin1->state == DebugSessionState::terminated);
    CHECK(fin1->exit_code == std::optional<std::int32_t>{0});

    // Attach (attached_external 소유권) 기본 종료는 disconnect(terminateDebuggee:false)여야 한다
    const auto sid2 = dbg.beginAttach("cppdbg", 4242);
    CHECK(sid2.has_value() && *sid2 == 2);
    CHECK(dbg.summary().ownership == DebugProcessOwnership::attached_external);
    CHECK(dbg.completeInitialize(*sid2));
    (void)dbg.takeOutboundFrames(*sid2);
    CHECK(dbg.requestTerminate(*sid2, false));
    const auto disc_frames = dbg.takeOutboundFrames(*sid2);
    CHECK(disc_frames.has_value() && disc_frames->size() == 1);
    CHECK(disc_frames->front().find("\"command\":\"disconnect\"") != std::string::npos);
    CHECK(disc_frames->front().find("\"terminateDebuggee\":false") != std::string::npos);
    CHECK(dbg.finishSession(*sid2, std::nullopt));

    // 타 스레드 호출 거부
    ErrorCode thread_err = ErrorCode::invalid_argument;
    std::thread worker([&]() {
        const auto res = dbg.removeWatch(*w1);
        if (!res) thread_err = res.error();
    });
    worker.join();
    CHECK(thread_err == ErrorCode::wrong_thread);

    CHECK(dbg.removeBreakpoint(*bp1));
    CHECK(dbg.removeWatch(*w1));
    return 0;
}

} // namespace

int main() {
    if (testDapFraming() != 0) return 1;
    if (testLaunchBreakpointStackWatchAndOwnership() != 0) return 1;
    std::cout << "core_debugger_dap_contracts PASS\n";
    return 0;
}
