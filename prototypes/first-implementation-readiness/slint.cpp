#include "probe.h"

#include <iostream>

int main() {
    auto component = ReadinessProbe::create();
    if (component->get_build_probe() != 23) {
        return 1;
    }
    std::cout << "Slint " GUI_EXPECTED_VERSION " compiled and instantiated a component without showing it\n";
}
