#pragma once
#include <cstdint>

// Counting binaries only. Observes staging-copy sites; does not implement a candidate's transaction.
namespace graphics_ui::transaction_probe {
struct Payload { bool supported = false; std::uint64_t records{}, fields{}, scalars{}; };
template<class T> struct PayloadTraits { static Payload describe(const T&) { return {}; } };
struct Counters {
    std::uint64_t attempts{}, copies{}, records{}, fields{}, scalars{}, unclassified{};
};
inline thread_local Counters counters;
inline void attempt() { ++counters.attempts; }
template<class T> void copied(const T& staged) {
    ++counters.copies;
    const auto payload = PayloadTraits<T>::describe(staged);
    if (!payload.supported) { ++counters.unclassified; return; }
    counters.records += payload.records; counters.fields += payload.fields; counters.scalars += payload.scalars;
}
}
