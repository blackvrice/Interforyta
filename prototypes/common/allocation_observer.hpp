#pragma once
#ifndef GUI_ALLOCATION_OBSERVER_STUDY
#error "The allocation observer belongs only in an explicitly isolated study executable"
#endif
#include <cstddef>
#include <cstdint>
#include <iosfwd>

namespace graphics_ui::allocation_study {
enum class Kind : unsigned { scalar,array,aligned_scalar,aligned_array };
enum Fault : std::uint64_t {
    ledger_overflow=1, event_overflow=2, reentrancy=4, thread_violation=8,
    out_of_scope_free=16, unknown_free=32, double_free=64, family_mismatch=128,
    failed_allocation=256, counter_overflow=512, unbalanced=1024, operation_error=2048
};
constexpr std::size_t ledger_capacity=8192,event_capacity=32768;
void begin(std::size_t slots=ledger_capacity,std::size_t events=event_capacity);
void enter(const char* operation);
void leave();
void finish();
void emit(std::ostream& out);
std::uint64_t faults();
std::size_t live_blocks();
class Operation {
public:
    explicit Operation(const char* name) {enter(name);}
    ~Operation() {leave();}
    Operation(const Operation&)=delete;
    Operation& operator=(const Operation&)=delete;
};
// Explicit fault/backing seams for native canaries. Never used to fabricate a
// successful model measurement or to run an invalid delete expression.
void fail_next_attempts(unsigned count);
void inject_reentry_once();
void test_release_attempt(void* pointer,Kind kind);
void test_counter_overflow();
void enable_reuse_backing();
void disable_reuse_backing();
}
