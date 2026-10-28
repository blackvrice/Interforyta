#pragma once
#include "settings_contract.hpp"
#include "dashboard_fixture.hpp"
#include <algorithm>
#include <chrono>
#include <utility>

namespace experiment {
namespace df=dashboard_fixture;
// Experiment domain data only. No selected GraphicsUI state or layout API.
struct DashboardData {
    std::string state="loading";
    int selected=-1;
    bool dark=true;
    int updated_index=-1;
    int logical_count=df::count,update_version=0;
    bool versioned_updates=false;
    std::string label(int index) const {
        auto text=(index==updated_index?"Updated Item ":"Item ")+std::to_string(index);
        if(versioned_updates&&index==updated_index)text+=" #"+std::to_string(update_version);
        return text;
    }
    void update() { if(selected>=0) {updated_index=selected;++update_version;} }
};
struct DashboardView {
    bool m1=false;
    int body_px=0,medium_px=0,latency_ms=0,component_instances=0;
    std::vector<style::Rect> card_bounds;
    style::Rect chart_bounds{};
    std::string error_text;
    int width=0,height=0,count=0,columns=0,rows=0,first=-1,last=-1,selected=-1;
    bool sidebar=false,ready=false,loading=false,error=false,dark=true;
    std::vector<std::string> cards;
    std::vector<int> chart;
    std::string last_label;
    style::Rect last_rect{};
    style::Rect list_rect{};
    float scroll_y=0;
    int update_version=0;
};
inline float dashboard_x(float width) { return width>=df::breakpoint?float(df::sidebar_width+40):24.f; }
inline float dashboard_chart_y(float width) { return width>=df::breakpoint?176.f:288.f; }
inline float dashboard_list_y(float width) { return dashboard_chart_y(width)+136.f; }
struct DashboardContract {
    std::string prefix,framework,virtualization;
    std::vector<Check> checks;
    std::vector<DashboardView> samples;
    int stage=0;
    bool complete=false;
    std::chrono::steady_clock::time_point theme_changed{};
    DashboardContract(std::string p,std::string f,std::string v):prefix(std::move(p)),framework(std::move(f)),virtualization(std::move(v)) {}
    void check(bool pass,std::string id,std::string detail) {
        checks.push_back({std::move(id),std::move(detail),pass});
        if(!pass) throw std::runtime_error(checks.back().id+": "+checks.back().detail);
    }
    void write() const {
        std::ofstream f(prefix+"-checks.json");
        f<<"{\"schema_version\":1,\"framework\":"<<std::quoted(framework)<<",\"virtualization\":"<<std::quoted(virtualization)
         <<",\"complete\":"<<(complete?"true":"false")<<",\"stage\":"<<stage<<",\"checks\":[";
        for(std::size_t i=0;i<checks.size();++i) { const auto& c=checks[i]; f<<(i?",":"")<<"{\"id\":"<<std::quoted(c.id)<<",\"passed\":"<<(c.passed?"true":"false")<<",\"detail\":"<<std::quoted(c.detail)<<"}"; }
        f<<"],\"row_samples\":[";
        for(std::size_t i=0;i<samples.size();++i) { const auto& s=samples[i]; f<<(i?",":"")<<"{\"width\":"<<s.width<<",\"model_count\":"<<s.count<<",\"submitted_or_realized_rows\":"<<s.rows<<",\"first\":"<<s.first<<",\"last\":"<<s.last<<",\"selected\":"<<s.selected<<"}"; }
        f<<"],\"scope\":\"Framework pointer actions and owned-window resize; OS input, IME, accessibility and runtime performance unmeasured\"}\n";
        if(!f) throw std::runtime_error("Dashboard evidence write failed");
    }
    template<class Driver> void advance(Driver& d) {
        try {
            auto v=d.dashboard_view();
            auto bounded=[&](const char* id) { samples.push_back(v); check(v.count==df::count && v.rows>0 && v.rows<=20,id,"100k logical rows; at most 20 actual submitted/realized rows; observed="+std::to_string(v.rows)); };
            switch(stage) {
            case 0: check(v.loading && !v.ready && !v.error,"D.loading","Loading indicator excludes ready/error content"); d.dashboard_click("ready"); break;
            case 1:
                check(v.ready && !v.loading && !v.error,"D.ready","Ready content replaces loading");
                check(v.cards==std::vector<std::string>(df::cards.begin(),df::cards.end()) && v.chart==std::vector<int>(df::chart.begin(),df::chart.end()),"D.cards-chart","Three displayed card values and eight chart data points match JSON");
                check(v.width==df::width && v.height==df::height && v.sidebar && v.columns==3,"D.wide-layout","1440x900 sidebar and three card columns");
                bounded("D.bounded-top"); check(v.first==0,"D.first-row","Top viewport includes row zero");
                d.dashboard_capture(prefix+"-wide-dark"); d.dashboard_click("end"); break;
            case 2: bounded("D.bounded-end"); check(v.last==df::selection,"D.last-row","End control scrolls to the final model row"); d.dashboard_select_last(); break;
            case 3: check(v.selected==df::selection,"D.select-last","Pointer selects final row by stable model index"); d.dashboard_click("update"); break;
            case 4: check(v.selected==df::selection && v.last_label=="Updated Item "+std::to_string(df::selection),"D.update-selected","Selected row text changes and selection persists"); d.dashboard_capture(prefix+"-end-dark"); d.dashboard_click("top"); break;
            case 5: bounded("D.bounded-return-top"); check(v.first==0 && v.selected==df::selection,"D.offscreen-selection","Selection survives scrolling out of view"); d.dashboard_click("end"); break;
            case 6: check(v.last==df::selection && v.selected==df::selection && v.last_label=="Updated Item "+std::to_string(df::selection),"D.return-updated","Returning to final row retains update and selection"); d.dashboard_resize(800,900); break;
            case 7: check(v.width==800 && v.height==900 && !v.sidebar && v.columns==1,"D.narrow-layout","800x900 hides sidebar and stacks cards; observed="+std::to_string(v.width)+"x"+std::to_string(v.height)+", columns="+std::to_string(v.columns)); bounded("D.bounded-narrow"); d.dashboard_capture(prefix+"-narrow-dark"); d.dashboard_click("theme"); theme_changed=std::chrono::steady_clock::now(); break;
            case 8:
                if(std::chrono::steady_clock::now()-theme_changed<std::chrono::milliseconds(250)) return;
                check(!v.dark,"D.light-theme","Pointer switches to Light theme; allow at least 250ms for native theme transitions"); d.dashboard_capture(prefix+"-narrow-light"); d.dashboard_click("error"); break;
            case 9: check(v.error && !v.ready && !v.loading,"D.error","Connection lost state excludes ready content"); d.dashboard_capture(prefix+"-error-light"); d.dashboard_click("retry"); break;
            case 10: check(v.ready && !v.error && v.selected==df::selection,"D.retry","Pointer Retry restores ready and retains selected ID"); d.dashboard_resize(df::width,df::height); break;
            case 11: check(v.sidebar && v.columns==3 && v.width==df::width,"D.restore-wide","Restoring width restores sidebar and card columns"); d.dashboard_capture(prefix+"-wide-light"); complete=true; write(); break;
            default: break;
            }
            ++stage;
        } catch(...) { write(); throw; }
    }
};
}
