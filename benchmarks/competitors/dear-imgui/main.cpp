#include <imgui.h>
#include <imgui_impl_opengl2.h>
#include <imgui_impl_win32.h>
#include <graphics-ui/research/fixtures.hpp>
#include "../common/win32_gl.hpp"
#include <chrono>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <deque>
#include <functional>
#include "../common/settings_contract.hpp"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
using graphics_ui::research::SettingsModel;
struct Screens {
    SettingsModel model;
    char username[256] = "Guest";
    int language = 0, screen = 0, selected = -1, state = 1;
    bool invalid = false;
    ImVec2 save_center{};
    experiment::style::Rect bounds[6]{};
    bool focus[6]{};
    SettingsModel rendered;
    static ImVec4 color(std::uint32_t c) { return {float((c>>16)&255)/255,float((c>>8)&255)/255,float(c&255)/255,1}; }
    void observe(experiment::Control c) {
        auto a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax(); auto i=static_cast<int>(c);
        bounds[i]={a.x,a.y,b.x-a.x,b.y-a.y}; focus[i]=ImGui::IsItemFocused();
    }
    void settings() {
        using namespace experiment;
        auto palette=model.dark?style::dark_palette:style::light_palette;
        auto p=style::panel; ImGui::GetWindowDrawList()->AddRectFilled({p.x,p.y},{p.x+p.w,p.y+p.h},ImGui::ColorConvertFloat4ToU32(color(palette.surface)));
        auto at=[](float y) { ImGui::SetCursorPos({24,y}); };
        at(24); ImGui::PushFont(nullptr,float(style::heading_px)); ImGui::TextUnformatted("Settings"); ImGui::PopFont();
        at(float(style::volume_y)); ImGui::TextUnformatted("Volume");
        at(style::volume.y); ImGui::SetNextItemWidth(style::volume.w); ImGui::SliderInt("##volume", &model.volume, 0, 100); observe(Control::volume);
        at(float(style::bound_y)); ImGui::Text("Bound volume: %d",model.volume);
        at(style::notifications.y); ImGui::Checkbox("Notifications", &model.notifications); observe(Control::notifications);
        const char* languages[] = {"English", "한국어", "日本語"};
        at(float(style::language_y)); ImGui::TextUnformatted("Language");
        at(style::language.y); ImGui::SetNextItemWidth(style::language.w);
        if (ImGui::Combo("##language", &language, languages, 3)) model.language = languages[language]; observe(Control::language);
        at(float(style::username_y)); ImGui::TextUnformatted("Username");
        at(style::username.y); ImGui::SetNextItemWidth(style::username.w);
        if(model.username!=username && model.username.size()<sizeof(username)) std::memcpy(username,model.username.c_str(),model.username.size()+1);
        if (ImGui::InputText("##username", username, sizeof(username))) model.username = username; observe(Control::username);
        at(style::dark.y); ImGui::Checkbox("Dark theme", &model.dark); observe(Control::dark);
        at(style::save.y); if (ImGui::Button("Save",{style::save.w,style::save.h})) invalid = !model.save(); observe(Control::save);
        auto lo=ImGui::GetItemRectMin(), hi=ImGui::GetItemRectMax();
        save_center = {(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f};
        at(float(style::error_y)); if (invalid) ImGui::TextColored(color(palette.error),"Username must contain 1..32 Unicode characters");
        at(float(style::saved_y)); ImGui::Text("Saved: %d",model.save_count);
        rendered=model; rendered.username=username; rendered.language=languages[language];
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
        auto p=model.dark?experiment::style::dark_palette:experiment::style::light_palette;
        auto& theme=ImGui::GetStyle(); theme.FramePadding={8,8}; theme.WindowPadding={0,0}; theme.FrameRounding=0; theme.FrameBorderSize=1;
        theme.Colors[ImGuiCol_WindowBg]=color(p.background); theme.Colors[ImGuiCol_Text]=color(p.text);
        theme.Colors[ImGuiCol_FrameBg]=color(p.surface); theme.Colors[ImGuiCol_Button]=color(p.surface);
        theme.Colors[ImGuiCol_Border]=color(p.accent);
        theme.Colors[ImGuiCol_CheckMark]=color(p.accent); theme.Colors[ImGuiCol_SliderGrab]=color(p.accent);
        ImGui::SetNextWindowPos({0,0}); ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("Experiment",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
        if(screen!=0) { const char* screens[]={"Settings","Dashboard","Editor"}; ImGui::Combo("Screen",&screen,screens,3); ImGui::Separator(); }
        if(screen==0) settings(); else if(screen==1) dashboard(); else editor();
        ImGui::End();
    }
};
struct ImGuiDriver {
    Screens& ui;
    std::deque<std::function<void(ImGuiIO&)>> input;
    experiment::Model model() const { return ui.model; }
    experiment::Model view() const { return ui.rendered; }
    void set_model(experiment::Model m) { ui.model=std::move(m); ui.invalid=false; ui.language=ui.model.language=="English"?0:ui.model.language=="한국어"?1:2; }
    experiment::style::Rect rect(experiment::Control c) const { return ui.bounds[static_cast<int>(c)]; }
    void pointer(float x,float y) {
        input.push_back([=](ImGuiIO& io) { io.AddMousePosEvent(x,y); io.AddMouseButtonEvent(0,true); });
        input.push_back([=](ImGuiIO& io) { io.AddMousePosEvent(x,y); io.AddMouseButtonEvent(0,false); });
    }
    void click(experiment::Control c) {
        auto r=rect(c); bool toggle=c==experiment::Control::notifications||c==experiment::Control::dark;
        pointer(r.x+(toggle?10:r.w/2),r.y+r.h/2);
    }
    void slider(int value) {
        auto r=rect(experiment::Control::volume); float grab=ImGui::GetStyle().GrabMinSize;
        pointer(r.x+2+grab/2+(r.w-4-grab)*value/100.f,r.y+r.h/2);
    }
    void key(experiment::Key k) {
        using experiment::Key;
        auto key=k==Key::down?ImGuiKey_DownArrow:k==Key::enter?ImGuiKey_Enter:k==Key::tab?ImGuiKey_Tab:k==Key::space?ImGuiKey_Space:k==Key::select_all?ImGuiKey_A:ImGuiKey_Backspace;
        bool ctrl=k==Key::select_all;
        input.push_back([=](ImGuiIO& io) { if(ctrl) io.AddKeyEvent(ImGuiMod_Ctrl,true); io.AddKeyEvent(key,true); });
        input.push_back([=](ImGuiIO& io) { io.AddKeyEvent(key,false); if(ctrl) io.AddKeyEvent(ImGuiMod_Ctrl,false); });
    }
    void text(std::string t) { input.push_back([t=std::move(t)](ImGuiIO& io) { io.AddInputCharactersUTF8(t.c_str()); }); }
    bool focused(experiment::Control c) const { return ui.focus[static_cast<int>(c)]; }
    bool invalid() const { return ui.invalid; }
    void capture(const std::string& path) { experiment::save_gl(path+".ppm",1000,700); }
};
int main(int argc,char** argv) try {
    bool smoke=argc>=3 && std::string_view(argv[1])=="--smoke";
    bool verify=argc>=3 && std::string_view(argv[1])=="--verify-settings";
    std::string output=smoke?argv[2]:"";
    int screen=argc>3?std::stoi(argv[3]):0;
    experiment::GlWindow window(screen?1440:1000,screen?900:700);
    IMGUI_CHECKVERSION(); ImGui::CreateContext();
    auto& io=ImGui::GetIO(); io.IniFilename=nullptr; io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;
    if(smoke||verify) io.ConfigInputTrickleEventQueue=false;
    if(!io.Fonts->AddFontFromFileTTF(experiment::style::font_file,float(experiment::style::body_px))) throw std::runtime_error("Common font unavailable");
    experiment::GlWindow::input=ImGui_ImplWin32_WndProcHandler;
    if(!ImGui_ImplWin32_InitForOpenGL(window.native()) || !ImGui_ImplOpenGL2_Init()) throw std::runtime_error("ImGui backend init failed");
    Screens ui; ui.screen=screen;
    ImGuiDriver driver{ui,{}};
    std::unique_ptr<experiment::SettingsContract> contract;
    if(verify) contract=std::make_unique<experiment::SettingsContract>(argv[2],"dear-imgui");
    std::vector<double> build_ms;
    for(int frame=0;window.poll();++frame) {
        ImGui_ImplOpenGL2_NewFrame(); ImGui_ImplWin32_NewFrame();
        if(!driver.input.empty()) { driver.input.front()(io); driver.input.pop_front(); }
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
        if(verify && frame>=12 && frame%4==0) { contract->advance(driver); if(contract->complete) break; }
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
    return verify && !contract->complete?1:0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
