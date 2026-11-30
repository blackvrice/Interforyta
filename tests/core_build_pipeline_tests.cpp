#include <graphics-ui/core/build_pipeline.hpp>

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

int testPresetsNoAutoRunAndStructuredDiagnostics() {
    auto model_res = BuildPipelineModel::create();
    CHECK(model_res.has_value());
    auto& model = **model_res;

    // 중복·빈 프리셋 거부
    CHECK(model.loadPresets({{"", "Bad", "Ninja", "out/x", "Debug", false}}) ==
          std::unexpected(ErrorCode::invalid_argument));
    CHECK(model.loadPresets({
              {"debug", "Debug", "Ninja", "out/debug", "Debug", false},
              {"debug", "Dup", "Ninja", "out/dup", "Debug", false},
          }) == std::unexpected(ErrorCode::invalid_argument));

    // 프리셋 로드: 절대 자동 실행되지 않는다(no auto execution on open).
    CHECK(model.loadPresets({
              {"debug", "Debug", "Ninja", "out/debug", "Debug", false},
              {"release-aot", "Release AOT", "Ninja", "out/release-aot", "Release", true},
          }).has_value());
    CHECK(model.state() == BuildRunState::idle);
    CHECK(model.runCount() == 0);
    CHECK(model.activePreset() == std::optional<std::string>("debug"));
    CHECK(model.selectPreset("release-aot").has_value());
    CHECK(model.selectPreset("nonexistent") == std::unexpected(ErrorCode::invalid_argument));

    // 생성된 헤더 -> 원본 GXML 소스맵 등록
    CHECK(model.registerSourceMap({
              {"out/gen/view.generated.hpp", 42, "ui/main.gxml", 17},
          }).has_value());

    // 명시적 빌드 시작
    const auto run1 = model.startRun(BuildStage::build, "release-aot", "sample_app");
    CHECK(run1.has_value() && *run1 == 1);
    CHECK(model.state() == BuildRunState::running);
    CHECK(model.runCount() == 1);

    // 실행 중 중복 실행·프리셋 변경은 busy 거부
    CHECK(model.startRun(BuildStage::run, "release-aot", "sample_app") == std::unexpected(ErrorCode::busy));
    CHECK(model.selectPreset("debug") == std::unexpected(ErrorCode::busy));

    // 청크 분할 스트리밍으로 MSVC·GCC·GXML 진단 입력
    CHECK(model.appendOutput(*run1, "[1/2] Building CXX...\nout\\gen\\view.generated.hpp(42,12): ").has_value());
    CHECK(model.appendOutput(*run1, "error C2065: 'missing_sym': undeclared identifier\r\n").has_value());
    CHECK(model.appendOutput(*run1, "src/app.cpp:10:5: warning: unused variable 'x'\n").has_value());
    CHECK(model.appendOutput(*run1, "ui/main.gxml:8:3: E_PROPERTY: Unsupported attribute 'bad'").has_value());

    const auto finished = model.finishRun(*run1, 1);
    CHECK(finished.has_value());
    CHECK(finished->state == BuildRunState::failed);
    CHECK(finished->exit_code == std::optional<std::int32_t>(1));
    CHECK(finished->error_count == 2);
    CHECK(finished->warning_count == 1);
    CHECK(model.outputLines().size() == 4);
    CHECK(model.diagnostics().size() == 3);

    // MSVC 진단 + 소스맵 역매핑 검증
    const auto& d0 = model.diagnostics()[0];
    CHECK(d0.file == "out/gen/view.generated.hpp" && d0.line == 42 && d0.column == 12);
    CHECK(d0.severity == BuildDiagnosticSeverity::error && d0.code == "C2065");
    CHECK(d0.mapped_source_file == std::optional<std::string>("ui/main.gxml"));
    CHECK(d0.mapped_source_line == std::optional<std::size_t>(17));

    // GCC 경고 검증
    const auto& d1 = model.diagnostics()[1];
    CHECK(d1.file == "src/app.cpp" && d1.line == 10 && d1.column == 5 &&
          d1.severity == BuildDiagnosticSeverity::warning);

    // GXML 오류 검증
    const auto& d2 = model.diagnostics()[2];
    CHECK(d2.file == "ui/main.gxml" && d2.line == 8 && d2.column == 3 &&
          d2.severity == BuildDiagnosticSeverity::error && d2.code == "E_PROPERTY");

    // 종료된 run_id 재사용은 stale_handle 거부
    CHECK(model.appendOutput(*run1, "late\n") == std::unexpected(ErrorCode::stale_handle));
    CHECK(model.requestCancel(*run1) == std::unexpected(ErrorCode::stale_handle));
    CHECK(model.finishRun(*run1, 0) == std::unexpected(ErrorCode::stale_handle));

    return 0;
}

int testCancelSuccessAndGuards() {
    auto model_res = BuildPipelineModel::create();
    CHECK(model_res.has_value());
    auto& model = **model_res;

    CHECK(model.loadPresets({{"debug", "Debug", "Ninja", "out/debug", "Debug", false}}).has_value());

    // 1) 정상 성공 실행
    const auto ok_run = model.startRun(BuildStage::configure, "debug");
    CHECK(ok_run.has_value());
    CHECK(model.appendOutput(*ok_run, "-- Configuring done\n").has_value());
    const auto ok_sum = model.finishRun(*ok_run, 0);
    CHECK(ok_sum.has_value() && ok_sum->state == BuildRunState::succeeded && ok_sum->error_count == 0);

    // 2) 취소 흐름: running -> cancelling -> cancelled
    const auto cancel_run = model.startRun(BuildStage::build, "debug", "app");
    CHECK(cancel_run.has_value());
    CHECK(model.requestCancel(*cancel_run).has_value());
    CHECK(model.state() == BuildRunState::cancelling);
    const auto cancel_sum = model.finishRun(*cancel_run, 0);
    CHECK(cancel_sum.has_value() && cancel_sum->state == BuildRunState::cancelled);

    // 3) 잘못된 UTF-8 청크 및 소유 스레드 위반 거부
    const auto utf_run = model.startRun(BuildStage::run, "debug", "app");
    CHECK(utf_run.has_value());
    CHECK(model.appendOutput(*utf_run, "\xFF\xFE") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(model.finishRun(*utf_run, 0).has_value());

    ErrorCode thread_err = ErrorCode::invalid_argument;
    std::thread worker([&]() {
        const auto r = model.startRun(BuildStage::build, "debug");
        if (!r) thread_err = r.error();
    });
    worker.join();
    CHECK(thread_err == ErrorCode::wrong_thread);

    return 0;
}

} // namespace

int main() {
    if (testPresetsNoAutoRunAndStructuredDiagnostics() != 0) return 1;
    if (testCancelSuccessAndGuards() != 0) return 1;
    std::cout << "core_build_pipeline_contracts: PASS\n";
    return 0;
}
