#include "host.hpp"
#include "execution.hpp"
#include <iostream>

int main(int argc, char**) try {
    if (argc != 1) throw std::invalid_argument("DSL candidate takes no oracle or external recording input");
    auto settings = dsl::selected::settings(), dashboard = dsl::selected::dashboard();
    auto trace = run_sessions(std::move(settings), std::move(dashboard));
    const auto counts = dsl::execution_counters;
    require(counts.frontend_calls == (dsl::selected::compiled ? 0 : 2), "Unexpected DSL frontend execution");
    require(counts.interpreted_frames == (dsl::selected::compiled ? 0 : input::expected_frames)
        && counts.compiled_frames == (dsl::selected::compiled ? input::expected_frames : 0), "Unexpected DSL renderer execution");
    pc::write_trace(std::cout, trace);
    std::cerr << "{\"dsl_execution\":{\"mode\":\"" << dsl::selected::mode << "\",\"frontend_calls\":" << counts.frontend_calls
        << ",\"interpreted_frames\":" << counts.interpreted_frames << ",\"compiled_frames\":" << counts.compiled_frames << "}}\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
