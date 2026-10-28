#pragma once
#include "../common/dashboard_contract.hpp"

// Reusable immediate-mode MetricCard with the bounds actually submitted to ImGui.
struct MetricCard {
    static experiment::style::Rect draw(const std::string& label,float x,float y,float w,ImU32 surface) {
        ImGui::SetCursorPos({x,y});
        ImGui::InvisibleButton("card-slot",{w,48});
        auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRectFilled(a,b,surface);
        ImGui::GetWindowDrawList()->AddText({a.x+12,a.y+(48-ImGui::GetFontSize())/2},ImGui::GetColorU32(ImGuiCol_Text),label.c_str());
        return {a.x,a.y,b.x-a.x,b.y-a.y};
    }
};
