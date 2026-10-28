#include <RmlUi/Core.h>
#include <RmlUi_Backend.h>
#include <graphics-ui/research/fixtures.hpp>
#include "../common/win32_gl.hpp"
#include <chrono>
#include <iostream>
#include <fstream>
#include <iterator>
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>
#include "../common/settings_contract.hpp"
#include "dashboard.hpp"
#include "editor.hpp"
struct Driver {
    Rml::Context* context; Rml::ElementDocument* document; experiment::Model& state; bool& rejected; Rml::DataModelHandle handle;
    Rml::Element* element(experiment::Control c) const {
        auto* e=document->GetElementById(experiment::names[static_cast<int>(c)]);
        if(!e) throw std::runtime_error("Missing RmlUi control"); return e;
    }
    experiment::Model model() const { return state; }
    void set_model(experiment::Model m) {
        state=std::move(m); rejected=false;
        for(auto key:{"volume","notifications","language","username","dark","save_count","invalid"}) handle.DirtyVariable(key);
    }
    experiment::Model view() const {
        using experiment::Control;
        auto m=model();
        m.volume=int(std::lround(std::stof(dynamic_cast<Rml::ElementFormControlInput*>(element(Control::volume))->GetValue())));
        m.username=dynamic_cast<Rml::ElementFormControlInput*>(element(Control::username))->GetValue();
        m.language=dynamic_cast<Rml::ElementFormControlSelect*>(element(Control::language))->GetValue();
        m.notifications=document->GetElementById("notifications-value")->HasAttribute("checked");
        m.dark=document->GetElementById("dark-value")->HasAttribute("checked"); return m;
    }
    experiment::style::Rect rect(experiment::Control c) const {
        auto* e=element(c); auto p=e->GetAbsoluteOffset(Rml::BoxArea::Border); auto s=e->GetBox().GetSize(Rml::BoxArea::Border);
        return {p.x,p.y,s.x,s.y};
    }
    void pointer(float x,float y) { context->ProcessMouseMove(int(std::lround(x)),int(std::lround(y)),0); context->ProcessMouseButtonDown(0,0); context->ProcessMouseButtonUp(0,0); }
    void click(experiment::Control c) {
        auto r=rect(c); bool toggle=c==experiment::Control::notifications||c==experiment::Control::dark;
        pointer(r.x+(toggle?10:r.w/2),r.y+r.h/2);
    }
    void slider(int value) { auto r=rect(experiment::Control::volume); pointer(r.x+1+8+(r.w-2-16)*value/100.f,r.y+r.h/2); }
    void key(experiment::Key k) {
        using experiment::Key; auto id=k==Key::down?Rml::Input::KI_DOWN:k==Key::enter?Rml::Input::KI_RETURN:k==Key::tab?Rml::Input::KI_TAB:
            k==Key::space?Rml::Input::KI_SPACE:k==Key::select_all?Rml::Input::KI_A:Rml::Input::KI_BACK;
        int modifiers=k==Key::select_all?Rml::Input::KM_CTRL:0;
        context->ProcessKeyDown(id,modifiers); context->ProcessKeyUp(id,modifiers);
    }
    void text(const std::string& t) { context->ProcessTextInput(t); }
    bool focused(experiment::Control c) const {
        auto* expected=c==experiment::Control::dark?document->GetElementById("dark-value"):element(c);
        return context->GetFocusElement()==expected;
    }
    bool invalid() const { auto* e=document->GetElementById("error-label"); return rejected && e && e->IsVisible(); }
    void capture(const std::string& path) { auto s=context->GetDimensions(); experiment::save_gl(path+".ppm",s.x,s.y); }
};
int main(int argc,char** argv) try {
    const auto runtime_entry=experiment::RuntimeClock::now();
    if(argc>=3&&(std::string_view(argv[1])=="--runtime-startup"||std::string_view(argv[1])=="--runtime-list"||std::string_view(argv[1])=="--runtime-idle"))return run_dashboard(argc,argv,runtime_entry);
    if(argc>=2 && (std::string_view(argv[1])=="--verify-editor" || std::string_view(argv[1])=="--editor"))return run_editor(argc,argv);
    if(argc>=2 && (std::string_view(argv[1])=="--verify-dashboard" || std::string_view(argv[1])=="--dashboard" || std::string_view(argv[1])=="--verify-m1" || std::string_view(argv[1])=="--m1-dashboard")) return run_dashboard(argc,argv);
    const bool smoke=argc>=3 && std::string_view(argv[1])=="--smoke";
    const bool verify=argc>=3 && std::string_view(argv[1])=="--verify-settings";
    if(!Backend::Initialize("GraphicsUI / RmlUi",1000,700,true)) throw std::runtime_error("RmlUi backend failed");
    Rml::SetSystemInterface(Backend::GetSystemInterface()); Rml::SetRenderInterface(Backend::GetRenderInterface());
    if(!Rml::Initialise()) throw std::runtime_error("RmlUi init failed");
    if(!Rml::LoadFontFace("C:/Windows/Fonts/malgun.ttf")) throw std::runtime_error("Research system font unavailable");
    auto* context=Rml::CreateContext("main",{1000,700});
    if(!context) throw std::runtime_error("RmlUi context failed");
    graphics_ui::research::SettingsModel settings;
    bool invalid=false;
    auto model=context->CreateDataModel("settings");
    if(!model) throw std::runtime_error("RmlUi model failed");
    model.Bind("volume",&settings.volume); model.Bind("notifications",&settings.notifications);
    model.Bind("language",&settings.language); model.Bind("username",&settings.username);
    model.Bind("dark",&settings.dark); model.Bind("save_count",&settings.save_count); model.Bind("invalid",&invalid);
    model.BindEventCallback("save",[&](Rml::DataModelHandle h,Rml::Event&,const Rml::VariantList&) {
        invalid=!settings.save(); h.DirtyVariable("invalid"); h.DirtyVariable("save_count");
    });
    auto handle=model.GetModelHandle();
    std::ifstream source(GUI_RML_SOURCE); if(!source) throw std::runtime_error("Cannot read RML fixture");
    std::string rml((std::istreambuf_iterator<char>(source)),std::istreambuf_iterator<char>());
    auto marker=rml.find("@TOKENS@"); if(marker==std::string::npos) throw std::runtime_error("Missing RML style marker");
    rml.replace(marker,8,GUI_RML_STYLE);
    auto* document=context->LoadDocumentFromMemory(rml,GUI_RML_SOURCE);
    if(!document) throw std::runtime_error("RML load failed"); document->Show();
    std::vector<double> samples;
    Driver driver{context,document,settings,invalid,handle};
    std::unique_ptr<experiment::SettingsContract> contract;
    if(verify) contract=std::make_unique<experiment::SettingsContract>(argv[2],"rmlui");
    for(int frame=0;Backend::ProcessEvents(context);++frame) {
        if(smoke && frame==8) { settings.username=""; handle.DirtyVariable("username"); }
        if(smoke && frame==10) document->GetElementById("save")->DispatchEvent("click",{});
        if(smoke && frame==15 && (!invalid || settings.save_count!=0)) throw std::runtime_error("Invalid Save was accepted");
        if(smoke && frame==18) {
            settings.volume=75; settings.notifications=false; settings.language="한국어"; settings.username="홍길동"; settings.dark=false;
            for(auto key:{"volume","notifications","language","username","dark"}) handle.DirtyVariable(key);
        }
        if(smoke && frame==20) document->GetElementById("save")->DispatchEvent("click",{});
        auto start=std::chrono::steady_clock::now(); context->Update();
        if(frame>=30) samples.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
        Backend::BeginFrame(); context->Render();
        if(verify && frame>=12 && frame%4==0) { contract->advance(driver); if(contract->complete) break; }
        if(smoke && frame==329) {
            if(settings.save_count!=1 || invalid) throw std::runtime_error("RmlUi event callback failed");
            auto size=context->GetDimensions(); experiment::save_gl(argv[2],size.x,size.y);
            std::cout<<"{\"scope\":\"CPU context Update only; excludes Render/GPU\",\"warmup\":30,\"samples_ms\":[";
            for(std::size_t i=0;i<samples.size();++i) std::cout<<(i?",":"")<<samples[i];
            std::cout<<"],\"save_count\":"<<settings.save_count<<",\"gpu_ms\":null,\"os_ime_tested\":false}\n";
            break;
        } Backend::PresentFrame();
    }
    bool success=!verify||contract->complete;
    Rml::Shutdown(); Backend::Shutdown(); return success?0:1;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
