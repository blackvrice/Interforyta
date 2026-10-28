#include "../benchmarks/competitors/common/settings_contract.hpp"
#include "../benchmarks/competitors/common/dashboard_contract.hpp"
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
    bool restore_dashboard=false;
    experiment::DashboardView dashboard_view() const {
        experiment::DashboardView v;
        if(restore_dashboard) { v.width=experiment::df::width; v.sidebar=true; v.columns=3; }
        return v;
    }
    void dashboard_click(const std::string&) {}
    void dashboard_select_last() {}
    void dashboard_resize(int,int) {}
    void dashboard_capture(const std::string&) { throw std::runtime_error("Dashboard capture unavailable"); }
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
    for(int stage=0;stage<12;++stage) {
        const auto prefix="broken-dashboard-"+std::to_string(stage);
        experiment::DashboardContract contract(prefix,"broken-host","negative-control"); contract.stage=stage;
        bool rejected=false;
        try { contract.advance(driver); } catch(const std::runtime_error&) { rejected=true; }
        if(!rejected || contract.complete || !std::filesystem::is_regular_file(prefix+"-checks.json")) throw std::runtime_error("Broken Dashboard accepted");
        std::filesystem::remove(prefix+"-checks.json");
    }
    driver.restore_dashboard=true;
    experiment::DashboardContract capture("broken-dashboard-capture","broken-host","negative-control"); capture.stage=11;
    bool rejected=false;
    try { capture.advance(driver); } catch(const std::runtime_error&) { rejected=true; }
    if(!rejected || capture.complete) throw std::runtime_error("Dashboard capture failure accepted");
    std::filesystem::remove("broken-dashboard-capture-checks.json");
    experiment::DashboardData rows; rows.selected=99999; rows.update(); rows.selected=0;
    if(rows.label(99999)!="Updated Item 99999" || rows.label(0)!="Item 0") throw std::runtime_error("Row updates follow selection instead of stable ID");
    std::cout<<"Broken Settings/Dashboard hosts and capture rejected; stable row updates verified\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
