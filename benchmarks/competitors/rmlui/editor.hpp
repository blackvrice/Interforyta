#pragma once
#include "dashboard.hpp"
#include "../common/editor_contract.hpp"
#include <deque>
#include <functional>

// Reuse only the owned-window/DOM/readback helpers, not Dashboard state or layout.
struct RmlEditor : RmlDashboard {
    experiment::EditorData editor;
    int shown_node=-2;
    std::deque<std::function<void()>> events;
    static std::string markup_editor(){
        using namespace experiment;std::ostringstream s;
        s<<"<rml><head><title>Editor</title><style>body{width:100%;height:100%;margin:0;font-family:Malgun Gothic;font-size:16px;}"
         <<".placed{position:absolute;box-sizing:border-box;} input{height:32px;padding:6px;border-width:1px;tab-index:auto;} .node{padding:6px;drag:clone;cursor:move;} #scene{padding:6px;border-width:1px;}";
        for(bool light:{false,true}){auto p=light?style::light_palette:style::dark_palette;auto selector=std::string(light?"body.light":"body");
            s<<selector<<"{background-color:"<<rgb(p.background)<<";color:"<<rgb(p.text)<<";}"<<selector<<" .panel,"<<selector<<" input{background-color:"<<rgb(p.surface)<<";color:"<<rgb(p.text)<<";}"
             <<selector<<" #viewport{background-color:"<<rgb(p.background)<<";}"<<selector<<" input,"<<selector<<" #scene{border-color:"<<rgb(p.accent)<<";}"<<selector<<" .selected{background-color:"<<rgb(p.accent)<<";}";
        }
        s<<"</style></head><body><div class='placed panel' id='tree'/><div class='placed panel' id='center'/><div class='placed panel' id='inspector'/>"
         <<"<input class='placed' type='button' id='save'>Save (Ctrl+S)</input><div class='placed' id='saves'/><input class='placed' type='button' id='theme'>Toggle theme</input>"
         <<"<div class='placed' id='scene'>Scene</div>";
        for(int i=0;i<3;++i)s<<"<div class='placed node' id='"<<ef::nodes[i]<<"' node-id='"<<i<<"'>"<<ef::nodes[i]<<"</div>";
        s<<"<div class='placed' id='viewport'/><div class='placed' id='viewport-label'>"<<ef::viewport<<"</div><div class='placed' id='console'>Console</div>";
        for(int i=0;i<2;++i)s<<"<div class='placed' id='console"<<i<<"'>"<<ef::console[i]<<"</div>";
        s<<"<div class='placed' id='inspector-title'>Inspector</div><div class='placed' id='selection'/>";
        for(auto axis:{"x","y","z"})s<<"<div class='placed' id='label-"<<axis<<"'>"<<axis<<"</div><input class='placed' type='text' id='"<<axis<<"'/>";
        s<<"<div class='placed' id='drops'/></body></rml>";return s.str();
    }
    void ProcessEvent(Rml::Event& event) override{
        using namespace experiment;auto* e=event.GetCurrentElement();auto id=e->GetId();
        if(event==Rml::EventId::Keydown){if(event.GetParameter<int>("key_identifier",-1)==Rml::Input::KI_S&&event.GetParameter<bool>("ctrl_key",false)){++editor.saves;event.StopPropagation();}return;}
        if(event==Rml::EventId::Dragdrop){auto* source=static_cast<Rml::Element*>(event.GetParameter<void*>("drag_element",nullptr));if(id=="scene"&&source)editor.drop(source->GetAttribute<int>("node-id",-1),"Scene");return;}
        if(event==Rml::EventId::Change){int axis=id=="x"?0:id=="y"?1:2;editor.edit(axis,event.GetParameter<Rml::String>("value",""));return;}
        if(id=="save")++editor.saves;
        else if(id=="theme")editor.dark=!editor.dark;
        else {int index=e->GetAttribute<int>("node-id",-1);if(index>=0&&index<3)editor.selected=index;}
    }
    void sync_editor(){
        using namespace experiment;auto size=context->GetDimensions();float w=float(size.x),h=float(size.y),right=w-ef::right;
        document->SetClass("light",!editor.dark);
        for(auto id:{"tree","center","inspector","scene","save","theme","viewport","console","x","y","z"}){auto r=editor_rect(id,w,h);place(id,r.x,r.y,r.w,r.h);}
        for(int i=0;i<3;++i){auto id=std::string(ef::nodes[i]);auto r=editor_rect(id,w,h);place(id,r.x,r.y,r.w,r.h);element(id)->SetClass("selected",i==editor.selected);}
        auto vp=editor_rect("viewport",w,h);place("viewport-label",vp.x+vp.w/2-140,vp.y+vp.h/2,280,32);
        auto console=editor_rect("console",w,h);for(int i=0;i<2;++i)place("console"+std::to_string(i),console.x,console.y+40+i*32,console.w,24);
        element("console")->SetProperty("font-size","20px");
        place("saves",152,24,200,24);element("saves")->SetInnerRML("Saved: "+std::to_string(editor.saves));
        place("inspector-title",right+16,96,268,36);element("inspector-title")->SetProperty("font-size","24px");
        place("selection",right+16,144,268,32);element("selection")->SetInnerRML(editor.selection());
        for(int i=0;i<3;++i)place(std::string("label-")+(i==0?"x":i==1?"y":"z"),right+16,196.f+i*48,32,32);
        place("drops",right+16,350,268,32);element("drops")->SetInnerRML("Accepted drops: "+std::to_string(editor.drops));
        if(shown_node!=editor.selected){for(int i=0;i<3;++i)element(i==0?"x":i==1?"y":"z")->SetAttribute("value",editor.selected<0?"":number(editor.positions[editor.selected][i]));shown_node=editor.selected;}
    }
    bool editor_idle() const{return events.empty();}
    void pump(){if(!events.empty()){events.front()();events.pop_front();}}
    experiment::style::Rect actual_rect(const std::string& id)const{auto* e=element(id);auto p=e->GetAbsoluteOffset(Rml::BoxArea::Border),s=e->GetBox().GetSize(Rml::BoxArea::Border);return {p.x,p.y,s.x,s.y};}
    experiment::EditorView editor_view()const{
        using namespace experiment;EditorView v;auto size=context->GetDimensions();v.width=size.x;v.height=size.y;v.dark=!document->IsClassSet("light");v.saves=editor.saves;v.shown_saves=std::stoi(element("saves")->GetInnerRML().substr(7));v.drops=editor.drops;v.selection=editor.selection();v.shown_selection=element("selection")->GetInnerRML();v.source=editor.source;v.target=editor.target;v.parent=editor.parent;
        for(int i=0;i<3;++i){v.panels[i]=actual_rect(i==0?"tree":i==1?"center":"inspector");auto* input=dynamic_cast<Rml::ElementFormControlInput*>(element(i==0?"x":i==1?"y":"z"));parse_number(input->GetValue(),v.xyz[i]);}
        v.tree={element("scene")->GetInnerRML()};for(auto n:ef::nodes)v.tree.push_back(element(std::string(n))->GetInnerRML());
        for(int i=0;i<2;++i)v.console.push_back(element("console"+std::to_string(i))->GetInnerRML());v.viewport=element("viewport-label")->GetInnerRML();v.model_x=editor.selected<0?0:editor.positions[editor.selected][0];return v;
    }
    void editor_click(const std::string& id){auto r=actual_rect(id);pointer(r.x+r.w/2,r.y+r.h/2);}
    void editor_select_all(){context->ProcessKeyDown(Rml::Input::KI_A,Rml::Input::KM_CTRL);context->ProcessKeyUp(Rml::Input::KI_A,Rml::Input::KM_CTRL);}
    void editor_text(const std::string& value){context->ProcessTextInput(value);}
    void editor_shortcut(){context->ProcessKeyDown(Rml::Input::KI_S,Rml::Input::KM_CTRL);context->ProcessKeyUp(Rml::Input::KI_S,Rml::Input::KM_CTRL);}
    void editor_drag(const std::string& source,const std::string& target){
        auto a=actual_rect(source),b=target=="outside"?experiment::style::Rect{500,64,100,8}:actual_rect(target);
        float sx=a.x+a.w/2,sy=a.y+a.h/2,tx=b.x+b.w/2,ty=b.y+b.h/2;
        events.push_back([=,this]{context->ProcessMouseMove(int(sx),int(sy),0);context->ProcessMouseButtonDown(0,0);});
        for(auto p:{std::pair{sx+20,sy},std::pair{(sx+tx)/2,(sy+ty)/2},std::pair{tx,ty}})events.push_back([=,this]{context->ProcessMouseMove(int(p.first),int(p.second),0);});
        events.push_back([this]{context->ProcessMouseButtonUp(0,0);});
    }
    void editor_capture(const std::string& path){dashboard_capture(path);}
};
inline int run_editor(int argc,char** argv){
    using namespace experiment;bool verify=argc>=3&&std::string_view(argv[1])=="--verify-editor";
    if(!Backend::Initialize("GraphicsUI RmlUi Editor",ef::width,ef::height,true))throw std::runtime_error("Editor backend failed");
    Rml::SetSystemInterface(Backend::GetSystemInterface());Rml::SetRenderInterface(Backend::GetRenderInterface());
    if(!Rml::Initialise()||!Rml::LoadFontFace(style::font_file))throw std::runtime_error("Editor initialization failed");
    RmlEditor host;host.context=Rml::CreateContext("editor",{ef::width,ef::height});if(!host.context)throw std::runtime_error("Editor context failed");
    host.document=host.context->LoadDocumentFromMemory(RmlEditor::markup_editor());if(!host.document)throw std::runtime_error("Editor document failed");
    for(auto id:{"save","theme","Camera","Light","Cube"})host.element(id)->AddEventListener("click",&host);
    for(auto id:{"x","y","z"})host.element(id)->AddEventListener("change",&host);
    host.element("scene")->AddEventListener("dragdrop",&host);host.document->AddEventListener("keydown",&host,true);
    host.document->Show();host.sync_editor();
    std::unique_ptr<EditorContract> contract;if(verify)contract=std::make_unique<EditorContract>(argv[2],"rmlui","native RmlUi drag:clone and dragdrop event payload from Context pointer gestures");
    for(int frame=0;Backend::ProcessEvents(host.context);++frame){host.pump();host.context->Update();host.sync_editor();host.context->Update();Backend::BeginFrame();host.context->Render();if(verify&&frame>=12&&frame%4==0){contract->advance(host);if(contract->complete)break;}Backend::PresentFrame();}
    bool passed=!verify||contract->complete;Rml::Shutdown();Backend::Shutdown();return passed?0:1;
}
