#include "aot_runtime.hpp"
#if defined(PROBE_MAPPED)
#define lookup controlled_missing_lookup
#endif
#include "generated_probe.hpp"
#if defined(PROBE_INFRASTRUCTURE)
static_assert(false, "controlled infrastructure failure");
#endif
int main(){return 0;}
