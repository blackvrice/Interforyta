#pragma once
#include "settings_contract.hpp"
#include "editor_fixture.hpp"
#include <chrono>
#include <cstdlib>
#include <sstream>

namespace experiment {
namespace ef=editor_fixture;
inline std::string number(float v) { std::ostringstream s; s<<v; return s.str(); }
inline bool parse_number(const std::string& text,float& result) {
    char* end=nullptr; float value=std::strtof(text.c_str(),&end);
    if(text.empty() || end!=text.c_str()+text.size() || !std::isfinite(value)) return false;
    result=value; return true;
}
struct EditorData {
    int selected=-1,saves=0,drops=0;
    bool dark=true;
    std::array<std::array<float,3>,3> positions={{{0,0,0},{0,5,0},ef::xyz}};
    std::string source,target,parent="Scene";
    std::string selection() const { return selected>=0?std::string(ef::nodes[selected]):"None"; }
    void edit(int axis,const std::string& value) { if(selected>=0 && axis>=0 && axis<3) parse_number(value,positions[selected][axis]); }
    bool drop(int payload,std::string_view destination) {
        if(payload!=2 || destination!="Scene") return false;
        source=ef::nodes[payload]; target=destination; parent=destination; ++drops; return true;
    }
};
inline style::Rect editor_rect(std::string_view id,float width=float(ef::width),float height=float(ef::height)) {
    float right=width-ef::right, center=width-ef::left-ef::right;
    if(id=="tree") return {0,80,float(ef::left),height-96};
    if(id=="center") return {float(ef::left),80,center,height-96};
    if(id=="inspector") return {right,80,float(ef::right),height-96};
    if(id=="scene") return {16,96,float(ef::left-32),32};
    for(int i=0;i<3;++i) if(id==ef::nodes[i]) return {32,152.f+48*i,float(ef::left-48),32};
    if(id=="save") return {16,16,120,32};
    if(id=="theme") return {width-160,16,144,32};
    if(id=="viewport") return {float(ef::left+16),96,center-32,height-340};
    if(id=="console") return {float(ef::left+16),height-220,center-32,180};
    for(int i=0;i<3;++i) if(id==std::string_view(i==0?"x":i==1?"y":"z")) return {right+64,188.f+i*48,200,32};
    return {500,64,100,8}; // Explicitly outside the Scene drop target.
}
struct EditorView {
    int width=0,height=0,saves=0,shown_saves=-1,drops=0;
    bool dark=true;
    std::array<style::Rect,3> panels{};
    std::vector<std::string> tree,console;
    std::string selection,shown_selection,source,target,parent,viewport;
    std::array<float,3> xyz{};
    float model_x=0;
};
struct EditorContract {
    std::string prefix,framework,drag_variant;
    std::vector<Check> checks;
    EditorView final_view;
    int stage=0;
    bool complete=false;
    std::chrono::steady_clock::time_point theme_changed{};
    EditorContract(std::string p,std::string f,std::string variant):prefix(std::move(p)),framework(std::move(f)),drag_variant(std::move(variant)) {}
    void check(bool pass,const char* id,const char* detail) { checks.push_back({id,detail,pass}); if(!pass) throw std::runtime_error(std::string(id)+": "+detail); }
    void write() const {
        std::ofstream f(prefix+"-checks.json");
        f<<"{\"schema_version\":1,\"framework\":"<<std::quoted(framework)<<",\"drag_variant\":"<<std::quoted(drag_variant)<<",\"complete\":"<<(complete?"true":"false")<<",\"stage\":"<<stage<<",\"checks\":[";
        for(std::size_t i=0;i<checks.size();++i) { auto& c=checks[i]; f<<(i?",":"")<<"{\"id\":"<<std::quoted(c.id)<<",\"passed\":"<<(c.passed?"true":"false")<<",\"detail\":"<<std::quoted(c.detail)<<"}"; }
        f<<"],\"final\":{\"saves\":"<<final_view.saves<<",\"shown_saves\":"<<final_view.shown_saves<<",\"drops\":"<<final_view.drops<<",\"source\":"<<std::quoted(final_view.source)<<",\"target\":"<<std::quoted(final_view.target)<<",\"parent\":"<<std::quoted(final_view.parent)<<",\"selection\":"<<std::quoted(final_view.selection)<<",\"shown_selection\":"<<std::quoted(final_view.shown_selection)<<",\"xyz\":["<<final_view.xyz[0]<<','<<final_view.xyz[1]<<','<<final_view.xyz[2]<<"],\"model_x\":"<<final_view.model_x<<"},\"scope\":\"Fixed three-pane baseline, framework input and internal drag/drop; placeholder viewport; no OS drag/drop, docking, persistence or performance claim\"}\n";
        if(!f) throw std::runtime_error("Editor evidence write failed");
    }
    template<class D> void advance(D& d) {
        if(!d.editor_idle()) return;
        try {
            auto v=d.editor_view(); final_view=v;
            switch(stage) {
            case 0: {
                check(v.width==ef::width && v.height==ef::height,"E.size","Editor matches fixture window size");
                bool panels=true; for(int i=0;i<3;++i) { auto r=v.panels[i], e=editor_rect(i==0?"tree":i==1?"center":"inspector"); panels &= std::abs(r.x-e.x)<=1 && std::abs(r.y-e.y)<=1 && std::abs(r.w-e.w)<=1 && std::abs(r.h-e.h)<=1; }
                check(panels,"E.split","Actual three fixed pane bounds match fixture widths");
                check(v.tree==std::vector<std::string>{"Scene","Camera","Light","Cube"},"E.tree","Scene and three child labels are present");
                check(v.viewport==ef::viewport,"E.placeholder","Viewport is explicitly labeled as a placeholder");
                check(v.console==std::vector<std::string>(ef::console.begin(),ef::console.end()),"E.console","Both fixture console messages are visible");
                check(v.saves==0 && v.shown_saves==0 && v.drops==0,"E.initial-receipts","No initial Save or accepted drop");
                d.editor_capture(prefix+"-initial-dark"); d.editor_click("Cube"); break;
            }
            case 1: check(v.selection=="Cube" && v.shown_selection=="Cube","E.selection","Tree pointer selection reaches C++ model and Inspector"); check(v.xyz==ef::xyz,"E.coordinates","Inspector shows Cube fixture coordinates"); d.editor_capture(prefix+"-selected-dark"); d.editor_click("x"); break;
            case 2: d.editor_select_all(); break;
            case 3: d.editor_text("2.5"); break;
            case 4: check(v.model_x==2.5f && v.xyz[0]==2.5f,"E.edit-binding","Inspector text input updates selected C++ node position"); d.editor_click("Camera"); break;
            case 5: check(v.selection=="Camera" && v.shown_selection=="Camera" && v.xyz[0]==0,"E.switch-selection","Inspector changes to Camera instead of stale Cube data"); d.editor_click("Cube"); break;
            case 6: check(v.selection=="Cube" && v.xyz[0]==2.5f,"E.retain-edit","Returning to Cube retains its own edited position"); d.editor_shortcut(); break;
            case 7: check(v.saves==1 && v.shown_saves==1,"E.shortcut","Ctrl+S produces exactly one displayed save receipt"); d.editor_click("save"); break;
            case 8: check(v.saves==2 && v.shown_saves==2,"E.toolbar-save","Toolbar Save adds exactly one receipt"); d.editor_drag("Cube","outside"); break;
            case 9: check(v.drops==0,"E.cancel-drop","Releasing outside Scene does not accept a drop"); d.editor_drag("Camera","scene"); break;
            case 10: check(v.drops==0,"E.reject-payload","Scene rejects the non-Cube payload"); d.editor_click("Cube"); break;
            case 11: d.editor_drag("Cube","scene"); break;
            case 12: check(v.drops==1 && v.source=="Cube" && v.target=="Scene" && v.parent=="Scene","E.accept-drop","Completed pointer gesture delivers Cube payload to Scene, beyond the initial parent value"); d.editor_drag("Cube","scene"); break;
            case 13: check(v.drops==2,"E.repeat-drop","Second independent gesture delivers once and resets drag state"); d.editor_capture(prefix+"-drop-dark"); d.editor_click("theme"); theme_changed=std::chrono::steady_clock::now(); break;
            case 14: if(std::chrono::steady_clock::now()-theme_changed<std::chrono::milliseconds(250)) return; check(!v.dark,"E.light-theme","Theme changes and native transitions settle"); d.editor_click("save"); break;
            case 15: check(v.saves==3 && v.shown_saves==3 && v.drops==2 && v.selection=="Cube" && v.shown_selection=="Cube" && v.xyz[0]==2.5f && v.model_x==2.5f,"E.final","Final Save is single; drag/drop preserves Cube selection and edited position"); d.editor_capture(prefix+"-final-light"); complete=true; write(); break;
            }
            ++stage;
        } catch(...) { write(); throw; }
    }
};
}
