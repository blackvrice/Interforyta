#include "../benchmarks/competitors/common/settings_contract.hpp"
#include "../benchmarks/competitors/common/dashboard_contract.hpp"
#include "../benchmarks/competitors/common/editor_contract.hpp"
#include "../benchmarks/competitors/common/m1_contract.hpp"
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
    bool bad_editor_drop=false,final_editor=false,editor_capture_called=false;
    bool editor_idle()const{return true;}
    experiment::EditorView editor_view()const{experiment::EditorView v;v.parent="Scene";if(bad_editor_drop)v.drops=5;if(final_editor){v.saves=3;v.shown_saves=3;v.drops=2;v.selection="Cube";v.shown_selection="Cube";v.xyz={2.5f,1,0};v.model_x=2.5f;}return v;}
    void editor_click(const std::string&){}
    void editor_select_all(){}
    void editor_text(const std::string&){}
    void editor_shortcut(){}
    void editor_drag(const std::string&,const std::string&){}
    void editor_capture(const std::string&){editor_capture_called=true;throw std::runtime_error("Editor capture unavailable");}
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
    rows.selected=99999;rows.update();
    if(rows.label(99999)!="Updated Item 99999")throw std::runtime_error("R2 changed baseline labels");
    rows.versioned_updates=true;rows.update();
    if(rows.update_version!=3||rows.label(99999)!="Updated Item 99999 #3")throw std::runtime_error("Repeated row updates are indistinguishable");
    rows.selected=0;rows.update();
    if(rows.label(0)!="Updated Item 0 #4"||rows.label(99999)!="Item 99999")throw std::runtime_error("Versioned update detached from stable ID");
    for(int stage:{0,1,4,5,6,7,8,9,10,12,13,14,15}){
        const auto prefix="broken-editor-"+std::to_string(stage);experiment::EditorContract contract(prefix,"broken-host","negative-control");contract.stage=stage;driver.bad_editor_drop=stage==9||stage==10;
        bool failed=false;try{contract.advance(driver);}catch(const std::runtime_error&){failed=true;}
        if(!failed||contract.complete||!std::filesystem::is_regular_file(prefix+"-checks.json"))throw std::runtime_error("Broken Editor accepted");
        std::filesystem::remove(prefix+"-checks.json");
    }
    driver.final_editor=true;experiment::EditorContract editor_capture("broken-editor-capture","broken-host","negative-control");editor_capture.stage=15;
    rejected=false;try{editor_capture.advance(driver);}catch(const std::runtime_error&){rejected=true;}
    if(!rejected||editor_capture.complete||!driver.editor_capture_called)throw std::runtime_error("Editor capture failure accepted");std::filesystem::remove("broken-editor-capture-checks.json");
    experiment::EditorData editor;
    if(editor.drop(0,"Scene")||editor.drop(2,"outside")||editor.drops!=0)throw std::runtime_error("Invalid editor payload accepted");
    if(!editor.drop(2,"Scene")||!editor.drop(2,"Scene")||editor.drops!=2)throw std::runtime_error("Delivery receipt missing");
    editor.selected=2;editor.edit(0,"2.5");editor.edit(0,"nan");editor.selected=0;editor.edit(0,"7");
    if(editor.positions[2][0]!=2.5f||editor.positions[0][0]!=7)throw std::runtime_error("Inspector edit not isolated per node");
    for(int stage=0;stage<10;++stage){
        auto prefix="broken-m1-"+std::to_string(stage);experiment::M1Contract contract(prefix,"broken-host");contract.stage=stage;
        bool failed=false;try{contract.advance(driver);}catch(const std::runtime_error&){failed=true;}
        if(!failed||contract.complete)throw std::runtime_error("Broken M1 host accepted");std::filesystem::remove(prefix+"-checks.json");
    }
    std::cout<<"Broken Settings/Dashboard/Editor/M1 hosts rejected; stable data and drop receipts verified\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
