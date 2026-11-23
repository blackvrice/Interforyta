#include <imgui.h>

#include <iostream>
#include <string_view>

int main() {
    if (!IMGUI_CHECKVERSION() || std::string_view(ImGui::GetVersion()) != GUI_EXPECTED_VERSION) {
        return 1;
    }
    ImGuiContext* context = ImGui::CreateContext();
    if (!context || ImGui::GetCurrentContext() != context) {
        ImGui::DestroyContext(context);
        return 1;
    }
    ImGui::DestroyContext(context);
    std::cout << "Dear ImGui " << ImGui::GetVersion() << " created and destroyed a context\n";
}
