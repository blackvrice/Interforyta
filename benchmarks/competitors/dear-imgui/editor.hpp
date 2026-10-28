#pragma once
#include "../common/editor_contract.hpp"
#include <map>
#include <cstring>

struct ImGuiEditor {
    experiment::EditorData state;
    experiment::EditorView view;
    std::map<std::string,experiment::style::Rect> controls;
    char values[3][64]{};
    int shown_node=-2;
    static ImVec4 color(std::uint32_t c){return {float((c>>16)&255)/255,float((c>>8)&255)/255,float(c&255)/255,1};}
    static ImU32 packed(std::uint32_t c){return ImGui::ColorConvertFloat4ToU32(color(c));}
    void at(experiment::style::Rect r){ImGui::SetCursorPos({r.x,r.y});}
    void observe(const std::string& id){auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();controls[id]={a.x,a.y,b.x-a.x,b.y-a.y};}
    bool button(const char* id,const char* label){at(experiment::editor_rect(id));ImGui::PushID(id);auto r=experiment::editor_rect(id);bool clicked=ImGui::Button(label,{r.w,r.h});observe(id);ImGui::PopID();return clicked;}
    void draw(){
        using namespace experiment;
        auto size=ImGui::GetIO().DisplaySize;auto p=state.dark?style::dark_palette:style::light_palette;
        view={};view.width=int(size.x);view.height=int(size.y);view.dark=state.dark;
        for(int i=0;i<3;++i){auto r=editor_rect(i==0?"tree":i==1?"center":"inspector",size.x,size.y);view.panels[i]=r;ImGui::GetWindowDrawList()->AddRectFilled({r.x,r.y},{r.x+r.w,r.y+r.h},packed(p.surface));}
        if(button("save","Save (Ctrl+S)"))++state.saves;
        if(ImGui::Shortcut(ImGuiMod_Ctrl|ImGuiKey_S,ImGuiInputFlags_RouteGlobal))++state.saves;
        ImGui::SetCursorPos({152,24});ImGui::Text("Saved: %d",state.saves);
        if(button("theme",state.dark?"Light theme":"Dark theme"))state.dark=!state.dark;
        at(editor_rect("scene"));ImGui::Selectable("Scene",false,0,{float(ef::left-32),32});observe("scene");view.tree.push_back("Scene");
        if(ImGui::BeginDragDropTarget()){
            if(const auto* payload=ImGui::AcceptDragDropPayload("EDITOR_NODE"))if(payload->IsDelivery()&&payload->DataSize==sizeof(int))state.drop(*static_cast<const int*>(payload->Data),"Scene");
            ImGui::EndDragDropTarget();
        }
        for(int i=0;i<3;++i){
            auto name=std::string(ef::nodes[i]);at(editor_rect(name));ImGui::PushID(i);
            if(ImGui::Selectable(name.c_str(),state.selected==i,0,{float(ef::left-48),32}))state.selected=i;
            observe(name);view.tree.push_back(name);
            if(ImGui::BeginDragDropSource()){ImGui::SetDragDropPayload("EDITOR_NODE",&i,sizeof(i));ImGui::TextUnformatted(name.c_str());ImGui::EndDragDropSource();}
            ImGui::PopID();
        }
        auto viewport=editor_rect("viewport",size.x,size.y);ImGui::GetWindowDrawList()->AddRectFilled({viewport.x,viewport.y},{viewport.x+viewport.w,viewport.y+viewport.h},packed(p.background));
        ImGui::SetCursorPos({viewport.x+viewport.w/2-140,viewport.y+viewport.h/2});ImGui::TextUnformatted(ef::viewport);view.viewport=ef::viewport;
        auto console=editor_rect("console",size.x,size.y);ImGui::SetCursorPos({console.x,console.y});ImGui::PushFont(nullptr,20);ImGui::TextUnformatted("Console");ImGui::PopFont();
        for(int i=0;i<2;++i){ImGui::SetCursorPos({console.x,console.y+40+i*32});ImGui::TextUnformatted(ef::console[i].data());view.console.emplace_back(ef::console[i]);}
        float right=size.x-ef::right;ImGui::SetCursorPos({right+16,96});ImGui::PushFont(nullptr,24);ImGui::TextUnformatted("Inspector");ImGui::PopFont();
        ImGui::SetCursorPos({right+16,144});ImGui::TextUnformatted(state.selection().c_str());view.shown_selection=state.selection();
        if(shown_node!=state.selected){for(int i=0;i<3;++i){auto value=state.selected<0?"":number(state.positions[state.selected][i]);std::strncpy(values[i],value.c_str(),sizeof(values[i])-1);}shown_node=state.selected;}
        for(int i=0;i<3;++i){const char* id=i==0?"x":i==1?"y":"z";auto r=editor_rect(id,size.x,size.y);ImGui::SetCursorPos({right+16,r.y+8});ImGui::TextUnformatted(i==0?"X":i==1?"Y":"Z");at(r);ImGui::SetNextItemWidth(r.w);ImGui::PushID(id);if(ImGui::InputText("##axis",values[i],sizeof(values[i])))state.edit(i,values[i]);observe(id);ImGui::PopID();parse_number(values[i],view.xyz[i]);}
        ImGui::SetCursorPos({right+16,350});ImGui::Text("Accepted drops: %d",state.drops);
        view.saves=state.saves;view.shown_saves=state.saves;view.drops=state.drops;view.selection=state.selection();view.source=state.source;view.target=state.target;view.parent=state.parent;view.model_x=state.selected<0?0:state.positions[state.selected][0];
    }
};
