#include <imgui.h>
#include <imgui_impl_opengl2.h>
#include <imgui_impl_win32.h>
#include <graphics-ui/research/fixtures.hpp>
#include "../common/win32_gl.hpp"
#include <chrono>
#include <cstring>
#include <filesystem>
#include <iostream>
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
using graphics_ui::research::SettingsModel;
struct Screens {
    SettingsModel model;
    char username[256] = "Guest";
    int language = 0, screen = 0, selected = -1, state = 1;
    bool invalid = false;
    ImVec2 save_center{};
    void settings() {
        ImGui::TextUnformatted("Settings");
        ImGui::SliderInt("Volume", &model.volume, 0, 100);
        ImGui::Text("Bound volume: %d",model.volume);
        ImGui::Checkbox("Notifications", &model.notifications);
        const char* languages[] = {"English", "한국어", "日本語"};
        if (ImGui::Combo("Language", &language, languages, 3)) model.language = languages[language];
        if (ImGui::InputText("Username", username, sizeof(username))) model.username = username;
        ImGui::Checkbox("Dark theme", &model.dark);
        if (ImGui::Button("Save")) invalid = !model.save();
        auto lo=ImGui::GetItemRectMin(), hi=ImGui::GetItemRectMax();
        save_center = {(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f};
        if (invalid) ImGui::TextColored({1,.3f,.3f,1},"Username must contain 1..32 Unicode characters");
        ImGui::Text("Saved: %d",model.save_count);
    }
    void dashboard() {
        ImGui::BeginChild("Sidebar",{220,0},true);
        ImGui::TextUnformatted("GraphicsUI / Research"); ImGui::Button("Overview");
        ImGui::Checkbox("Dark theme", &model.dark); ImGui::EndChild(); ImGui::SameLine();
        ImGui::BeginChild("Dashboard");
        ImGui::TextUnformatted("Dashboard");
        const char* states[]={"loading","ready","error"}; ImGui::Combo("State",&state,states,3);
        if (state == 0) ImGui::TextUnformatted("Loading...");
        else if (state == 2) { ImGui::TextUnformatted("Connection lost"); if (ImGui::Button("Retry")) state=1; }
        else {
            if (ImGui::BeginTable("Cards",ImGui::GetContentRegionAvail().x<680 ? 1:3)) {
                for (auto label:{"Projects: 12","Active jobs: 3","Completed: 48"}) {
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(label);
                } ImGui::EndTable();
            }
            float chart[]={12,18,15,28,21,35,31,43};
            ImGui::PlotLines("Activity",chart,8,0,nullptr,0,50,{0,100});
            if (ImGui::BeginChild("VirtualList",{0,400},true)) {
                ImGuiListClipper clipper; clipper.Begin(100000,40);
                while (clipper.Step()) for(int i=clipper.DisplayStart;i<clipper.DisplayEnd;++i) {
                    ImGui::PushID(i); std::string text="Item "+std::to_string(i);
                    if (ImGui::Selectable(text.c_str(),selected==i,0,{0,40})) selected=i;
                    ImGui::PopID();
                }
            } ImGui::EndChild();
        } ImGui::EndChild();
    }
    void editor() {
        ImGui::TextUnformatted("Editor Shell / Split baseline");
        if (ImGui::Button("Save") || ImGui::Shortcut(ImGuiMod_Ctrl|ImGuiKey_S)) ++model.save_count;
        ImGui::SameLine(); ImGui::Text("Saved: %d",model.save_count);
        if(ImGui::BeginTable("Split",3,ImGuiTableFlags_Resizable|ImGuiTableFlags_Borders)) {
            ImGui::TableNextColumn();
            if(ImGui::TreeNodeEx("Scene",ImGuiTreeNodeFlags_DefaultOpen)) {
                for(int i=0;i<3;++i) {
                    const char* name=i==0?"Camera":i==1?"Light":"Cube";
                    if(ImGui::Selectable(name,selected==i)) selected=i;
                    if(ImGui::BeginDragDropSource()) { ImGui::SetDragDropPayload("SCENE_ITEM",&i,sizeof(i)); ImGui::TextUnformatted(name); ImGui::EndDragDropSource(); }
                } ImGui::TreePop();
            }
            if(ImGui::BeginDragDropTarget()) { if(ImGui::AcceptDragDropPayload("SCENE_ITEM")) {} ImGui::EndDragDropTarget(); }
            ImGui::TableNextColumn(); ImGui::Button("GPU Viewport (placeholder)",{0,350});
            ImGui::Separator(); ImGui::TextUnformatted("Console\nProject loaded\nReady");
            ImGui::TableNextColumn(); ImGui::TextUnformatted("Inspector");
            ImGui::Text("Selection: %d",selected); static float xyz[]={0,1,0}; ImGui::DragFloat3("Position",xyz);
            ImGui::EndTable();
        }
    }
    void draw() {
        if(model.dark) ImGui::StyleColorsDark(); else ImGui::StyleColorsLight();
        ImGui::SetNextWindowPos({0,0}); ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("Experiment",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
        const char* screens[]={"Settings","Dashboard","Editor"}; ImGui::Combo("Screen",&screen,screens,3);
        ImGui::Separator(); if(screen==0) settings(); else if(screen==1) dashboard(); else editor();
        ImGui::End();
    }
};
int main(int argc,char** argv) try {
    bool smoke=argc>=3 && std::string_view(argv[1])=="--smoke";
    std::string output=smoke?argv[2]:"";
    int screen=argc>3?std::stoi(argv[3]):0;
    experiment::GlWindow window(screen?1440:1000,screen?900:700);
    IMGUI_CHECKVERSION(); ImGui::CreateContext();
    auto& io=ImGui::GetIO(); io.IniFilename=nullptr; io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;
    if(smoke) io.ConfigInputTrickleEventQueue=false;
    io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/malgun.ttf",16);
    experiment::GlWindow::input=ImGui_ImplWin32_WndProcHandler;
    if(!ImGui_ImplWin32_InitForOpenGL(window.native()) || !ImGui_ImplOpenGL2_Init()) throw std::runtime_error("ImGui backend init failed");
    Screens ui; ui.screen=screen;
    std::vector<double> build_ms;
    for(int frame=0;window.poll();++frame) {
        ImGui_ImplOpenGL2_NewFrame(); ImGui_ImplWin32_NewFrame();
        if(smoke && screen==0) {
            if(frame==8) { ui.model.username=""; ui.username[0]=0; }
            if(frame==9||frame==19) { io.AddMousePosEvent(ui.save_center.x,ui.save_center.y); io.AddMouseButtonEvent(0,true); }
            if(frame==10||frame==20) { io.AddMousePosEvent(ui.save_center.x,ui.save_center.y); io.AddMouseButtonEvent(0,false); }
            if(frame==15 && ui.model.save_count!=0) throw std::runtime_error("Invalid Save was accepted");
            if(frame==18) { ui.model.volume=75; ui.model.notifications=false; ui.model.language="한국어"; ui.language=1; ui.model.username="홍길동"; std::memcpy(ui.username,"홍길동",sizeof("홍길동")); ui.model.dark=false; }
        }
        auto start=std::chrono::steady_clock::now();
        ImGui::NewFrame(); ui.draw(); ImGui::Render();
        if(frame>=30) build_ms.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
        int w,h; window.size(w,h); glViewport(0,0,w,h); glClearColor(.08f,.1f,.14f,1); glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
        if(smoke && frame==329) {
            if(screen==0 && ui.model.save_count!=1) throw std::runtime_error("Save UI event failed");
            experiment::save_gl(output,w,h);
            std::cout << "{\"scope\":\"CPU NewFrame+author+Render; excludes GL backend/GPU\",\"warmup\":30,\"samples_ms\":[";
            for(std::size_t i=0;i<build_ms.size();++i) std::cout << (i?",":"") << build_ms[i];
            std::cout << "],\"save_count\":" << ui.model.save_count << ",\"gpu_ms\":null,\"os_ime_tested\":false}\n";
            break;
        }
        window.present();
        if(!smoke) Sleep(8);
    }
    experiment::GlWindow::input=nullptr;
    ImGui_ImplOpenGL2_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
