#include <graphics-ui/core/profiler.hpp>

#include <cmath>
#include <iostream>
#include <limits>
#include <thread>

namespace {

int fail(const char* expr, int line) {
    std::cerr << "FAIL at line " << line << ": " << expr << "\n";
    return 1;
}

#define CHECK(...) do { if (!(__VA_ARGS__)) return fail(#__VA_ARGS__, __LINE__); } while (false)

bool near(double a, double b, double eps = 1e-6) {
    return std::fabs(a - b) <= eps;
}

int testProvenanceNullGpuAndOverhead() {
    using namespace graphics_ui::core;

    auto prof_res = ProfilerSessionModel::create();
    CHECK(prof_res.has_value());
    auto& prof = **prof_res;

    CHECK(prof.state() == ProfilerState::idle);
    CHECK(prof.computeReport() == std::unexpected(ErrorCode::closed));
    CHECK(prof.startCapture(ProfilerProvenance{"", "WARP", "settings", false, false}) ==
          std::unexpected(ErrorCode::invalid_argument));
    CHECK(prof.startCapture(ProfilerProvenance{"D3D12", "WARP", "", false, false}) ==
          std::unexpected(ErrorCode::invalid_argument));

    // 1. GPU 타임스탬프 미지원 + 프로파일링 OFF 기준선 캡처
    const auto cap_off = prof.startCapture(ProfilerProvenance{"Headless", "CPU", "settings_scroll", false, false});
    CHECK(cap_off.has_value() && *cap_off == 1);
    CHECK(prof.startCapture(ProfilerProvenance{"Headless", "CPU", "dup", false, false}) ==
          std::unexpected(ErrorCode::busy));

    // 미지원 GPU 타임스탬프 / OFF 상태 오버헤드 / 음수 / NaN 주입 거부
    ProfilerFrameSample bad_gpu{1, 10.0, 20.0, 5.0, 1.0, 12.0, std::nullopt, 1024, std::nullopt, std::nullopt};
    CHECK(prof.recordFrame(*cap_off, bad_gpu) == std::unexpected(ErrorCode::invalid_argument));
    ProfilerFrameSample bad_ovh{1, 10.0, 20.0, 5.0, 1.0, std::nullopt, 2.0, 1024, std::nullopt, std::nullopt};
    CHECK(prof.recordFrame(*cap_off, bad_ovh) == std::unexpected(ErrorCode::invalid_argument));
    ProfilerFrameSample bad_neg{1, -1.0, 20.0, 5.0, 1.0, std::nullopt, std::nullopt, 1024, std::nullopt, std::nullopt};
    CHECK(prof.recordFrame(*cap_off, bad_neg) == std::unexpected(ErrorCode::invalid_argument));
    ProfilerFrameSample bad_nan{
        1, std::numeric_limits<double>::quiet_NaN(), 20.0, 5.0, 1.0, std::nullopt, std::nullopt, 1024, std::nullopt, std::nullopt};
    CHECK(prof.recordFrame(*cap_off, bad_nan) == std::unexpected(ErrorCode::invalid_argument));
    CHECK(prof.samples().empty());

    // 10프레임 기록 (CPU total: 100..1000 us, wait: 10..100 us, GPU: nullopt)
    for (std::uint64_t i = 1; i <= 10; ++i) {
        ProfilerFrameSample s{
            i,
            static_cast<double>(i * 40),
            static_cast<double>(i * 50),
            static_cast<double>(i * 10),
            static_cast<double>(i * 10),
            std::nullopt,
            std::nullopt,
            i * 4096u,
            std::nullopt,
            std::nullopt,
        };
        CHECK(prof.recordFrame(*cap_off, s));
    }

    CHECK(prof.recordFrame(*cap_off + 7, ProfilerFrameSample{}) == std::unexpected(ErrorCode::stale_handle));
    const auto rep_off = prof.stopCapture(*cap_off);
    CHECK(rep_off.has_value());
    CHECK(rep_off->frame_count == 10);
    CHECK(near(rep_off->cpu_total_us.p50_us, 500.0));
    CHECK(near(rep_off->cpu_total_us.p95_us, 1000.0));
    CHECK(near(rep_off->wait_fence_us.p50_us, 50.0));
    CHECK(!rep_off->gpu_pass_us.has_value()); // 미지원 GPU 필드는 반드시 nullopt
    CHECK(!rep_off->instrumentation_overhead_us.has_value());
    CHECK(rep_off->peak_core_pmr_bytes == 40960u);
    CHECK(!rep_off->peak_process_working_set_bytes.has_value());
    CHECK(!rep_off->peak_gpu_dedicated_bytes.has_value());
    CHECK(prof.recordFrame(*cap_off, ProfilerFrameSample{}) == std::unexpected(ErrorCode::closed));

    // 2. GPU 타임스탬프 지원 + 계측 ON 캡처
    const auto cap_on = prof.startCapture(ProfilerProvenance{"D3D12", "GTX 1660 SUPER", "settings_scroll", true, true});
    CHECK(cap_on.has_value() && *cap_on == 2);
    for (std::uint64_t i = 1; i <= 10; ++i) {
        ProfilerFrameSample s{
            i,
            static_cast<double>(i * 40) + 10.0,
            static_cast<double>(i * 50) + 10.0,
            static_cast<double>(i * 10) + 5.0,
            static_cast<double>(i * 10),
            static_cast<double>(i * 30),
            25.0,
            i * 4096u,
            64u * 1024u * 1024u + i * 1024u,
            16u * 1024u * 1024u,
        };
        CHECK(prof.recordFrame(*cap_on, s));
    }
    const auto rep_on = prof.stopCapture(*cap_on);
    CHECK(rep_on.has_value());
    CHECK(rep_on->provenance.backend_name == "D3D12");
    CHECK(rep_on->provenance.adapter_name == "GTX 1660 SUPER");
    CHECK(rep_on->gpu_pass_us.has_value() && near(rep_on->gpu_pass_us->p50_us, 150.0));
    CHECK(rep_on->instrumentation_overhead_us.has_value() &&
          near(rep_on->instrumentation_overhead_us->p50_us, 25.0));
    CHECK(rep_on->peak_process_working_set_bytes == std::optional<std::uint64_t>{64u * 1024u * 1024u + 10240u});
    CHECK(rep_on->peak_gpu_dedicated_bytes == std::optional<std::uint64_t>{16u * 1024u * 1024u});

    // 3. OFF vs ON 오버헤드 비교
    const auto cmp = ProfilerSessionModel::compareOverhead(*rep_off, *rep_on);
    CHECK(cmp.has_value());
    CHECK(cmp->workload_id == "settings_scroll");
    CHECK(near(cmp->cpu_p50_delta_us, 25.0));
    CHECK(near(cmp->cpu_p95_delta_us, 25.0));
    CHECK(cmp->cpu_p50_overhead_ratio.has_value() && near(*cmp->cpu_p50_overhead_ratio, 0.05));

    // 서로 다른 workload 비교 거부
    ProfilerAggregateReport other_rep = *rep_on;
    other_rep.provenance.workload_id = "different_workload";
    CHECK(ProfilerSessionModel::compareOverhead(*rep_off, other_rep) ==
          std::unexpected(ErrorCode::invalid_argument));

    // 타 스레드 호출 거부
    ErrorCode thread_err = ErrorCode::invalid_argument;
    std::thread worker([&]() {
        const auto r = prof.computeReport();
        if (!r) thread_err = r.error();
    });
    worker.join();
    CHECK(thread_err == ErrorCode::wrong_thread);
    return 0;
}

} // namespace

int main() {
    if (testProvenanceNullGpuAndOverhead() != 0) return 1;
    std::cout << "core_profiler_contracts PASS\n";
    return 0;
}
