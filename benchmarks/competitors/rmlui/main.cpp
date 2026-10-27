#include <RmlUi/Core.h>
#include <RmlUi_Backend.h>
#include <graphics-ui/research/fixtures.hpp>
#include "../common/win32_gl.hpp"
#include <chrono>
#include <iostream>
int main(int argc,char** argv) try {
    const bool smoke=argc>=3 && std::string_view(argv[1])=="--smoke";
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
    auto* document=context->LoadDocument(GUI_RML_SOURCE);
    if(!document) throw std::runtime_error("RML load failed"); document->Show();
    std::vector<double> samples;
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
        if(smoke && frame==329) {
            if(settings.save_count!=1 || invalid) throw std::runtime_error("RmlUi event callback failed");
            auto size=context->GetDimensions(); experiment::save_gl(argv[2],size.x,size.y);
            std::cout<<"{\"scope\":\"CPU context Update only; excludes Render/GPU\",\"warmup\":30,\"samples_ms\":[";
            for(std::size_t i=0;i<samples.size();++i) std::cout<<(i?",":"")<<samples[i];
            std::cout<<"],\"save_count\":"<<settings.save_count<<",\"gpu_ms\":null,\"os_ime_tested\":false}\n";
            break;
        } Backend::PresentFrame();
    }
    Rml::Shutdown(); Backend::Shutdown(); return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
