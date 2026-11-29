#include <fontconfig/fontconfig.h>
#include <cstdlib>
#include <cstdio>
// Test executable owns the process: release Fontconfig's process-global
// initialization after automatic test objects are destroyed, before LSan.
namespace {
void shutdownFontconfig() {
    FcFini();
    std::fputs("test process Fontconfig shutdown complete\n", stderr);
}
__attribute__((constructor)) void registerShutdown() {
    if (std::atexit(shutdownFontconfig) != 0) std::abort();
}
}
