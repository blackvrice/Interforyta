// 15. Game Runtime UI (GameRuntimeHost HUD 예산 및 프레임 계약)
#include <graphics-ui/core/game_runtime.hpp>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    GameRuntimeCapabilities caps{};
    GameUiBudget budget{};
    budget.max_cpu_budget_us = 1500.0;
    auto host = GameRuntimeHost::create(caps, budget);
    if (!host) return 1;
    std::cout << "EX15_GAME_RUNTIME_UI_PASS max_cpu_us=" << budget.max_cpu_budget_us << "\n";
    return 0;
}
