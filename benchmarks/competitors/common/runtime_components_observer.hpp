#pragma once

#include "runtime_components_phases.hpp"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace r4 {
struct ObserverProfile {
    bool resources = false;
    bool gpu = false;
    bool work = false;
};

inline ObserverProfile observer_profile(std::string_view profile) {
    if (profile == "none") return {};
    if (profile == "resources") return {true, false, false};
    if (profile == "gpu") return {false, true, false};
    if (profile == "work") return {false, false, true};
    if (profile == "all") return {true, true, true};
    throw std::runtime_error("R4 unknown observer profile");
}

struct ObservedCall {
    std::optional<std::int64_t>* sample;
    PhaseClock::time_point started;

    explicit ObservedCall(std::optional<std::int64_t>* slot)
        : sample(slot), started(slot ? PhaseClock::now() : PhaseClock::time_point{}) {}
    ObservedCall(const ObservedCall&) = delete;
    ObservedCall& operator=(const ObservedCall&) = delete;
    ~ObservedCall() {
        if (sample)
            *sample = phase_ns(started, PhaseClock::now());
    }
};

inline void write_call_ns(std::ostream& out, std::optional<std::int64_t> ns) {
    if (ns)
        out << *ns;
    else
        out << "null";
}

struct GlObservedCalls {
    std::optional<std::int64_t> begin, end, read_rgb, result;

    void write(std::ostream& out) const {
        out << "{\"begin_query_ns\":";
        write_call_ns(out, begin);
        out << ",\"end_query_ns\":";
        write_call_ns(out, end);
        out << ",\"read_gl_rgb_ns\":";
        write_call_ns(out, read_rgb);
        out << ",\"query_result_ns\":";
        write_call_ns(out, result);
        out << '}';
    }
};
}
