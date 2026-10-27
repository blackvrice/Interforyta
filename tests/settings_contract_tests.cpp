#include "../benchmarks/competitors/common/settings_contract.hpp"
#include <filesystem>
#include <iostream>

// A deliberately broken host must never emit a completed acceptance result.
struct BrokenDriver {
    experiment::Model model() const { return {}; }
    experiment::Model view() const { return {}; }
    experiment::style::Rect rect(experiment::Control) const { return {}; }
    void set_model(experiment::Model) {}
    void slider(int) {}
    void click(experiment::Control) {}
    void key(experiment::Key) {}
    void text(const std::string&) {}
    bool focused(experiment::Control) const { return false; }
    bool invalid() const { return false; }
    void capture(const std::string&) { throw std::runtime_error("capture unavailable"); }
};
int main() try {
    BrokenDriver driver;
    for(int stage : {0, 2, 4, 8, 11, 12, 15, 19, 20, 22, 23, 24}) {
        const auto prefix="broken-settings-"+std::to_string(stage);
        experiment::SettingsContract contract(prefix,"broken-host");
        contract.stage=stage;
        bool rejected=false;
        try { contract.advance(driver); } catch(const std::runtime_error&) { rejected=true; }
        if(!rejected || contract.complete) throw std::runtime_error("Broken host accepted at stage "+std::to_string(stage));
        if(!std::filesystem::is_regular_file(prefix+"-checks.json")) throw std::runtime_error("Failure evidence missing");
        std::filesystem::remove(prefix+"-checks.json");
    }
    std::cout<<"Broken binding/input/focus/validation/capture rejected\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
