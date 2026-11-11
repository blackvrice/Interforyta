#include "host.hpp"
#include "execution.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif

std::string fingerprint(const std::string& data) {
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char byte : data) { hash ^= byte; hash *= 1099511628211ull; }
    std::ostringstream out; out << std::hex << std::setfill('0') << std::setw(16) << hash; return out.str();
}
int main(int argc, char**) try {
    if (argc != 1) throw std::invalid_argument("DSL profiler takes no input recordings");
    using Clock = std::chrono::steady_clock;
    std::cout << std::setprecision(17) << "{\"schema_version\":1,\"case_id\":\"p2-dsl-execution-pilot-v1\",\"protocol_sha256\":\""
        << GUI_DSL_PROFILE_SHA << "\",\"mode\":\"" << dsl::selected::mode << "\",\"samples\":[";
    for (int cycle = 0; cycle < 40; ++cycle) {
        dsl::execution_counters = {};
        const auto start = Clock::now();
        auto settings = dsl::selected::settings(), dashboard = dsl::selected::dashboard();
        const auto prepared = Clock::now();
        auto trace = run_sessions(std::move(settings), std::move(dashboard));
        const auto completed = Clock::now();
        const auto counters = dsl::execution_counters;
        std::ostringstream wire; pc::write_trace(wire, trace);
        const auto hash = fingerprint(wire.str());
        if (cycle) std::cout << ',';
        std::cout << "{\"cycle\":" << cycle << ",\"warmup\":" << (cycle < 10 ? "true" : "false")
            << ",\"prepare_wall_ms\":" << std::chrono::duration<double, std::milli>(prepared - start).count()
            << ",\"fixture_wall_ms\":" << std::chrono::duration<double, std::milli>(completed - prepared).count()
            << ",\"frontend_calls\":" << counters.frontend_calls << ",\"interpreted_frames\":" << counters.interpreted_frames
            << ",\"compiled_frames\":" << counters.compiled_frames << ",\"frames\":" << trace.frames.size()
            << ",\"trace_fnv1a64\":\"" << hash << '"';
#ifdef _WIN32
        PROCESS_MEMORY_COUNTERS_EX memory{};
        if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)))
            throw std::runtime_error("DSL process memory sampling failed");
        std::cout << ",\"memory_status\":\"win32-process-snapshot\",\"private_bytes\":" << memory.PrivateUsage
            << ",\"working_set_bytes\":" << memory.WorkingSetSize << ",\"peak_working_set_bytes\":" << memory.PeakWorkingSetSize;
#else
        std::cout << ",\"memory_status\":\"unavailable-platform\",\"private_bytes\":null,\"working_set_bytes\":null,\"peak_working_set_bytes\":null";
#endif
        std::cout << '}';
    }
    std::cout << "]}\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
