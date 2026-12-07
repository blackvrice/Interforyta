// 13. Hybrid App (C++ Two-Way Binding + Validation + GXML Hot Reload)
#include <graphics-ui/core/gxml_advanced.hpp>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    GxmlBindingEngine binder;
    if (!binder.registerValidator({"positive", [](const StateValue& v) -> Result<void> {
        const auto* n = std::get_if<std::int64_t>(&v);
        return (n && *n > 0) ? Result<void>{} : std::unexpected(ErrorCode::invalid_argument);
    }, "Must be > 0"})) return 1;
    if (!binder.bind({"speed", "speed", BindingMode::two_way, "", "positive"})) return 2;
    if (!binder.pushFromUi("speed", StateValue{std::int64_t{10}})) return 3;

    GxmlHotReloadController reload;
    if (!reload.applySource(1, R"(<Panel id="hud" text="v1" />)", R"(Panel { opacity: 0.9; })")) return 4;
    std::cout << "EX13_HYBRID_APP_PASS reload_v=" << reload.currentVersion() << "\n";
    return 0;
}
