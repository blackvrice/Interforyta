#pragma once

#include <chrono>
#include <ostream>

namespace r4 {
using PhaseClock = std::chrono::steady_clock;

struct RenderMarks {
    PhaseClock::time_point prepared{};
    PhaseClock::time_point drawn{};
};

inline auto phase_ns(PhaseClock::time_point entry, PhaseClock::time_point mark) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(mark - entry).count();
}

inline void write_phase(std::ostream& out, PhaseClock::time_point entry, PhaseClock::time_point mark) {
    if (mark == PhaseClock::time_point{})
        out << "null";
    else
        out << phase_ns(entry, mark);
}
}
