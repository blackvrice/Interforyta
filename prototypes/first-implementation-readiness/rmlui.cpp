#include <RmlUi/Core/Core.h>

#include <iostream>

int main() {
    if (Rml::GetVersion() != GUI_EXPECTED_VERSION || !Rml::Initialise()) {
        std::cerr << "RmlUi version or initialization mismatch: " << Rml::GetVersion() << '\n';
        return 1;
    }
    Rml::Shutdown();
    std::cout << "RmlUi " << Rml::GetVersion() << " initialized and shut down with the FreeType engine\n";
}
