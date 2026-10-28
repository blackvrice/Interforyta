#include "app.h"
#include <graphics-ui/research/fixtures.hpp>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include "../common/settings_contract.hpp"
#include "../common/dashboard_contract.hpp"
#include "../common/m1_contract.hpp"
#include "../common/runtime_startup.hpp"
#include "../common/runtime_list.hpp"
#include "../common/runtime_idle.hpp"
#include "../common/editor_contract.hpp"
#include <deque>
#include <functional>
namespace {
ThemeTokens theme(experiment::style::Palette p) {
    ThemeTokens t; t.background=slint::Color::from_argb_encoded(p.background); t.surface=slint::Color::from_argb_encoded(p.surface);
    t.text=slint::Color::from_argb_encoded(p.text); t.accent=slint::Color::from_argb_encoded(p.accent); t.error=slint::Color::from_argb_encoded(p.error); return t;
}
struct Driver {
    slint::ComponentHandle<App>& app;
    experiment::Model model() const {
        return {int(std::lround(app->get_volume())),app->get_notifications(),app->get_language().data(),
            app->get_username().data(),app->get_dark(),app->get_save_count()};
    }
    void set_model(experiment::Model m) {
        app->set_volume(float(m.volume)); app->set_notifications(m.notifications); app->set_language(slint::SharedString(m.language));
        app->set_username(slint::SharedString(m.username)); app->set_dark(m.dark); app->set_save_count(m.save_count); app->set_invalid(false);
    }
    experiment::Model view() const {
        auto m=model(); m.volume=int(std::lround(app->invoke_shown_volume())); m.username=app->invoke_shown_username().data();
        m.language=app->invoke_shown_language().data(); m.notifications=app->invoke_shown_notifications(); return m;
    }
    experiment::style::Rect rect(experiment::Control c) const {
        using experiment::Control;
        auto r=c==Control::volume?app->invoke_volume_rect():c==Control::notifications?app->invoke_notifications_rect():
            c==Control::language?app->invoke_language_rect():c==Control::username?app->invoke_username_rect():
            c==Control::dark?app->invoke_dark_rect():app->invoke_save_rect();
        return {r.x,r.y,r.w,r.h};
    }
    void pointer(float x,float y) {
        auto& w=app->window(); slint::LogicalPosition p; p.x=x; p.y=y;
        w.dispatch_pointer_move_event(p); w.dispatch_pointer_press_event(p,slint::PointerEventButton::Left);
        w.dispatch_pointer_release_event(p,slint::PointerEventButton::Left);
    }
    void click(experiment::Control c) {
        auto r=rect(c); bool toggle=c==experiment::Control::notifications||c==experiment::Control::dark;
        pointer(r.x+(toggle?10:r.w/2),r.y+r.h/2);
    }
    // The pinned Fluent Slider maps a track press across its full logical width.
    void slider(int v) { auto r=rect(experiment::Control::volume); pointer(r.x+r.w*v/100.f,r.y+r.h/2); }
    void stroke(slint::SharedString s) { app->window().dispatch_key_press_event(s); app->window().dispatch_key_release_event(s); }
    void key(experiment::Key key) {
        using experiment::Key; namespace k=slint::platform::key_codes;
        if(key==Key::select_all) { app->window().dispatch_key_press_event(k::Control); stroke("a"); app->window().dispatch_key_release_event(k::Control); return; }
        if(key==Key::space) stroke(" ");
        else stroke(key==Key::down?k::DownArrow:key==Key::enter?k::Return:key==Key::tab?k::Tab:k::Backspace);
    }
    void text(const std::string& t) { stroke(slint::SharedString(t)); }
    bool focused(experiment::Control c) const {
        return c==experiment::Control::username?app->invoke_username_focused():c==experiment::Control::dark?app->invoke_dark_focused():app->invoke_save_focused();
    }
    bool invalid() const { return app->get_invalid() && app->invoke_error_visible(); }
    void capture(const std::string& path) {
        auto image=app->window().take_snapshot(); if(!image) throw std::runtime_error("Slint snapshot failed");
        std::ofstream f(path+".ppm",std::ios::binary); f<<"P6\n"<<image->width()<<' '<<image->height()<<"\n255\n";
        for(const auto& p:*image) { f.put(static_cast<char>(p.r)); f.put(static_cast<char>(p.g)); f.put(static_cast<char>(p.b)); }
        if(!f) throw std::runtime_error("Slint capture write failed");
    }
};
struct DashboardDriver {
    Driver& input;
    experiment::DashboardData state;
    int begin=-1,end=-1,updated=-2,latency=24,version=-1;
    void refresh() {
        auto& app=input.app;
        auto range=graphics_ui::research::visible_range(state.logical_count,-app->get_dashboard_scroll(),experiment::df::viewport_height,experiment::df::row_height,experiment::df::overscan);
        if(begin==int(range.begin) && end==int(range.end) && updated==state.updated_index && version==state.update_version) return;
        begin=int(range.begin); end=int(range.end); updated=state.updated_index;version=state.update_version;
        auto rows=std::make_shared<slint::VectorModel<DashboardRow>>();
        for(int i=begin;i<end;++i) { DashboardRow row; row.id=i; row.label=slint::SharedString(state.label(i)); rows->push_back(row); }
        app->set_dashboard_rows(rows);
    }
    void action(const std::string& name) {
        auto& app=input.app;
        if(name=="end") app->set_dashboard_scroll(-float(state.logical_count*experiment::df::row_height-experiment::df::viewport_height));
        else if(name=="top") app->set_dashboard_scroll(0);
        else if(name=="update") { state.update(); refresh(); }
        else if(name=="latency") { latency=42; app->get_dashboard_cards()->set_row_data(3,slint::SharedString("Latency: 42 ms")); }
        else if(name=="theme") { state.dark=!state.dark; app->set_dark(state.dark); }
        else { state.state=name=="retry"?"ready":name; app->set_load_state(slint::SharedString(state.state)); }
        refresh();
    }
    experiment::DashboardView dashboard_view() const {
        auto& app=input.app; experiment::DashboardView v;
        v.width=app->invoke_dashboard_window_width(); v.height=app->invoke_dashboard_window_height();
        v.count=app->get_dashboard_count(); v.columns=app->invoke_dashboard_columns(); v.sidebar=app->invoke_dashboard_sidebar_visible();
        v.ready=app->get_load_state()=="ready"; v.loading=app->get_load_state()=="loading"; v.error=app->get_load_state()=="error";
        auto lr=app->invoke_dashboard_list_rect();v.list_rect={lr.x,lr.y,lr.w,lr.h};v.scroll_y=-app->get_dashboard_scroll();v.update_version=state.update_version;
        v.selected=app->get_dashboard_selected(); v.dark=app->get_dark();
        v.m1=app->get_m1();v.body_px=app->invoke_dashboard_font_px();v.medium_px=app->get_dashboard_medium();v.latency_ms=latency;v.error_text=app->invoke_dashboard_error_text().data();
        if(v.ready) {
            auto cards=app->get_dashboard_cards(); for(std::size_t i=0;i<cards->row_count();++i) v.cards.emplace_back(cards->row_data(i)->data());
            v.component_instances=int(cards->row_count());
            for(std::size_t i=0;i<cards->row_count();++i){auto r=app->invoke_dashboard_card_rect(int(i));v.card_bounds.push_back({r.x,r.y,r.w,r.h});}
            auto cr=app->invoke_dashboard_chart_rect();v.chart_bounds={cr.x,cr.y,cr.w,cr.h};
            auto chart=app->get_dashboard_chart(); for(std::size_t i=0;i<chart->row_count();++i) v.chart.push_back(*chart->row_data(i));
            auto rows=app->get_dashboard_rows(); v.rows=int(rows->row_count());
            if(v.rows) { auto first=*rows->row_data(0),last=*rows->row_data(v.rows-1); v.first=first.id; v.last=last.id; v.last_label=last.label.data();
                auto r=app->invoke_dashboard_list_rect(); v.last_rect={r.x,r.y+last.id*experiment::df::row_height+app->get_dashboard_scroll(),r.w,float(experiment::df::row_height)}; }
        }
        return v;
    }
    void dashboard_click(const std::string& name) {
        auto v=dashboard_view(); float x=v.m1?(v.width>=900?268.f:24.f):experiment::dashboard_x(float(v.width)),y=64,w=100;
        if(name=="theme") { x=float(v.width-170); y=24; w=146; }
        else if(name=="ready") x+=108;
        else if(name=="error") x+=216;
        else if(name=="retry") { y=160; w=120; }
        else if(name=="top"||name=="end"||name=="update"||name=="latency") { y=(v.m1?(v.width>=900?180.f:236.f):experiment::dashboard_chart_y(float(v.width)))+96; x+=name=="top"?0:name=="end"?88:name=="update"?176:344; w=(name=="update"||name=="latency")?160:80; }
        input.pointer(x+w/2,y+16);
    }
    void dashboard_select_last() { auto r=dashboard_view().last_rect; input.pointer(r.x+50,r.y+r.h/2); }
    void dashboard_select_first(){auto r=dashboard_view().list_rect;input.pointer(r.x+50,r.y+20);}
    void dashboard_resize(int w,int h) { input.app->window().set_size(slint::LogicalSize({float(w),float(h)})); }
    void dashboard_capture(const std::string& path) { input.capture(path); }
};
struct EditorDriver {
    Driver& input;
    experiment::EditorData state;
    std::deque<std::function<void()>> events;
    auto& app() const {return input.app;}
    void refresh() {
        app()->set_editor_selection(slint::SharedString(state.selection()));
        app()->set_editor_x(slint::SharedString(state.selected<0?"":experiment::number(state.positions[state.selected][0])));
        app()->set_editor_y(slint::SharedString(state.selected<0?"":experiment::number(state.positions[state.selected][1])));
        app()->set_editor_z(slint::SharedString(state.selected<0?"":experiment::number(state.positions[state.selected][2])));
        app()->set_editor_saves(state.saves);app()->set_editor_drops(state.drops);
    }
    experiment::style::Rect rect(const std::string& name) const {auto r=app()->invoke_editor_rect(slint::SharedString(name));return {r.x,r.y,r.w,r.h};}
    bool editor_idle() const {return events.empty();}
    void pump() {if(!events.empty()){events.front()();events.pop_front();}}
    experiment::EditorView editor_view() const {
        experiment::EditorView v;v.width=app()->invoke_editor_width();v.height=app()->invoke_editor_height();v.saves=state.saves;v.shown_saves=app()->get_editor_saves();v.drops=state.drops;v.dark=app()->get_dark();
        v.selection=state.selection();v.shown_selection=app()->invoke_editor_shown_selection().data();v.source=state.source;v.target=state.target;v.parent=state.parent;
        for(int i=0;i<3;++i)v.panels[i]=rect(i==0?"tree":i==1?"center":"inspector");
        v.tree={"Scene"};auto nodes=app()->get_editor_nodes();for(std::size_t i=0;i<nodes->row_count();++i)v.tree.emplace_back(nodes->row_data(i)->data());
        auto console=app()->get_editor_messages();for(std::size_t i=0;i<console->row_count();++i)v.console.emplace_back(console->row_data(i)->data());
        v.viewport=app()->get_editor_viewport().data();
        experiment::parse_number(app()->invoke_editor_shown_x().data(),v.xyz[0]);experiment::parse_number(app()->invoke_editor_shown_y().data(),v.xyz[1]);experiment::parse_number(app()->invoke_editor_shown_z().data(),v.xyz[2]);
        v.model_x=state.selected<0?0:state.positions[state.selected][0];return v;
    }
    void editor_click(const std::string& id) {auto r=rect(id);input.pointer(r.x+r.w/2,r.y+r.h/2);}
    void editor_select_all(){input.key(experiment::Key::select_all);}
    void editor_text(const std::string& s){input.text(s);}
    void editor_shortcut(){namespace k=slint::platform::key_codes;app()->window().dispatch_key_press_event(k::Control);input.stroke("s");app()->window().dispatch_key_release_event(k::Control);}
    void editor_drag(const std::string& source,const std::string& target) {
        auto a=rect(source),b=target=="outside"?experiment::style::Rect{500,64,100,8}:rect(target);
        float sx=a.x+a.w/2,sy=a.y+a.h/2,tx=b.x+b.w/2,ty=b.y+b.h/2;
        auto move=[this](float x,float y){slint::LogicalPosition p;p.x=x;p.y=y;app()->window().dispatch_pointer_move_event(p);};
        events.push_back([=,this]{move(sx,sy);slint::LogicalPosition p;p.x=sx;p.y=sy;app()->window().dispatch_pointer_press_event(p,slint::PointerEventButton::Left);});
        for(auto p:{std::pair{sx+20,sy},std::pair{(sx+tx)/2,(sy+ty)/2},std::pair{tx,ty}})events.push_back([=]{move(p.first,p.second);});
        events.push_back([=,this]{slint::LogicalPosition p;p.x=tx;p.y=ty;app()->window().dispatch_pointer_release_event(p,slint::PointerEventButton::Left);});
    }
    void editor_capture(const std::string& path){input.capture(path);}
};
}
int main(int argc,char** argv) try {
    const auto runtime_entry=experiment::RuntimeClock::now();
    const experiment::RuntimeIdleOptions idle_options(argc,argv);
    const bool runtime_idle=idle_options.enabled;
    std::shared_ptr<experiment::RuntimeIdleCounters> idle_counters;
    if(runtime_idle)idle_counters=std::make_shared<experiment::RuntimeIdleCounters>(idle_options,argv[2],"slint");
    const experiment::RuntimeListOptions list_options(argc,argv);
    const bool runtime_list=list_options.enabled;
    const bool runtime_startup=argc>=3&&std::string_view(argv[1])=="--runtime-startup";
    const bool m1_mode=runtime_idle || runtime_list || runtime_startup || (argc>=2 && (std::string_view(argv[1])=="--verify-m1" || std::string_view(argv[1])=="--m1-dashboard"));
    auto app=App::create();
    app->set_m1(m1_mode);app->set_dashboard_medium(m1_mode?20:16);
    auto dark=experiment::style::dark_palette,light=experiment::style::light_palette;
    if(m1_mode)dark.accent=light.accent=0xffa778ed;
    app->set_dark_tokens(theme(dark)); app->set_light_tokens(theme(light));
    if(runtime_idle){auto error=app->window().set_rendering_notifier([idle_counters](slint::RenderingState state,slint::GraphicsAPI){if(state==slint::RenderingState::BeforeRendering)idle_counters->render();});if(error){idle_counters->data->render_supported=0;idle_counters->render_notifier_error=int(*error);}}
    Driver driver{app};
    DashboardDriver dashboard_driver{driver};
    dashboard_driver.state.logical_count=list_options.count;dashboard_driver.state.versioned_updates=runtime_list;
    EditorDriver editor_driver{driver};
    auto editor_nodes=std::make_shared<slint::VectorModel<slint::SharedString>>();for(auto n:experiment::ef::nodes)editor_nodes->push_back(slint::SharedString(std::string(n)));
    auto editor_console=std::make_shared<slint::VectorModel<slint::SharedString>>();for(auto n:experiment::ef::console)editor_console->push_back(slint::SharedString(std::string(n)));
    app->set_editor_nodes(editor_nodes);app->set_editor_messages(editor_console);app->set_editor_viewport(experiment::ef::viewport);app->set_editor_left(experiment::ef::left);app->set_editor_right(experiment::ef::right);
    app->on_editor_select([&](int id){if(id>=0 && id<3){editor_driver.state.selected=id;editor_driver.refresh();}});
    app->on_editor_edit([&](int axis,slint::SharedString value){editor_driver.state.edit(axis,value.data());});
    app->on_editor_action([&](slint::SharedString action){if(action=="save")++editor_driver.state.saves;else if(action=="theme"){editor_driver.state.dark=!editor_driver.state.dark;app->set_dark(editor_driver.state.dark);}app->set_editor_saves(editor_driver.state.saves);});
    app->on_editor_drop([&](int id,float x,float y){auto r=editor_driver.rect("scene");if(x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h){editor_driver.state.drop(id,"Scene");app->set_editor_drops(editor_driver.state.drops);}});
    editor_driver.refresh();
    auto cards=std::make_shared<slint::VectorModel<slint::SharedString>>(); for(auto s:experiment::df::cards) cards->push_back(slint::SharedString(std::string(s)));
    if(m1_mode)cards->push_back(slint::SharedString("Latency: 24 ms"));
    auto chart=std::make_shared<slint::VectorModel<int>>(); for(int p:experiment::df::chart) chart->push_back(p);
    app->set_dashboard_cards(cards); app->set_dashboard_chart(chart); app->set_dashboard_count(dashboard_driver.state.logical_count);
    app->set_dashboard_row_height(experiment::df::row_height); app->set_dashboard_viewport_height(experiment::df::viewport_height);
    app->on_dashboard_scrolled([&] { dashboard_driver.refresh(); });
    app->on_dashboard_action([&](slint::SharedString name) { dashboard_driver.action(name.data()); });
    app->on_dashboard_select([&](int id) { dashboard_driver.state.selected=id; app->set_dashboard_selected(id); });
    dashboard_driver.refresh();
    const bool smoke=argc>=3 && std::string_view(argv[1])=="--smoke";
    if(argc>3&&!runtime_list&&!runtime_idle) app->set_screen(std::stoi(argv[3]));
    app->on_save_requested([&] {
        auto model=driver.model(); app->set_invalid(!model.save()); app->set_save_count(model.save_count);
    });
    int exit_code=0;
    const bool verify_m1=argc>=3 && std::string_view(argv[1])=="--verify-m1";
    const bool verify=argc>=3 && std::string_view(argv[1])=="--verify-settings";
    const bool verify_dashboard=argc>=3 && std::string_view(argv[1])=="--verify-dashboard";
    const bool verify_editor=argc>=3 && std::string_view(argv[1])=="--verify-editor";
    if(verify_editor || (argc>=2 && std::string_view(argv[1])=="--editor"))app->set_screen(2);
    if(m1_mode || verify_dashboard || (argc>=2 && std::string_view(argv[1])=="--dashboard")) { app->set_screen(1); app->set_load_state("loading"); }
    std::unique_ptr<experiment::M1Contract> m1_contract;
    std::unique_ptr<experiment::SettingsContract> contract;
    std::unique_ptr<experiment::DashboardContract> dashboard_contract;
    std::unique_ptr<experiment::EditorContract> editor_contract;
    slint::Timer steps;
    std::unique_ptr<experiment::RuntimeList> list_probe;
    if(runtime_list){
        list_probe=std::make_unique<experiment::RuntimeList>(argv[2],"slint",list_options);
        steps.start(slint::TimerMode::Repeated,std::chrono::milliseconds(16),[&]{try{dashboard_driver.refresh();list_probe->advance(dashboard_driver);if(list_probe->complete){steps.stop();slint::quit_event_loop();}}catch(const std::exception& e){std::cerr<<e.what()<<'\n';exit_code=1;steps.stop();slint::quit_event_loop();}});
    }
    std::unique_ptr<experiment::RuntimeStartup> runtime_probe;
    if(runtime_startup||runtime_idle){
        runtime_probe=std::make_unique<experiment::RuntimeStartup>(runtime_entry,argv[2],"slint");
        steps.start(slint::TimerMode::Repeated,std::chrono::milliseconds(16),[&]{
            try{dashboard_driver.refresh();runtime_probe->advance(dashboard_driver);if(runtime_probe->complete){steps.stop();if(runtime_idle)idle_counters->ready();else slint::quit_event_loop();}}
            catch(const std::exception& e){std::cerr<<e.what()<<'\n';exit_code=1;steps.stop();slint::quit_event_loop();}
        });
    }
    if(verify || verify_dashboard || verify_editor || verify_m1) {
        if(verify_m1)m1_contract=std::make_unique<experiment::M1Contract>(argv[2],"slint");
        else
        if(verify) contract=std::make_unique<experiment::SettingsContract>(argv[2],"slint");
        else if(verify_dashboard) dashboard_contract=std::make_unique<experiment::DashboardContract>(argv[2],"slint","custom bounded window model + Slint Flickable; delegate input count");
        else editor_contract=std::make_unique<experiment::EditorContract>(argv[2],"slint","custom TouchArea internal pointer drag/drop, payload and target validation");
        slint::Timer::single_shot(std::chrono::milliseconds(250),[&] {
            app->window().dispatch_window_active_changed_event(true);
            steps.start(slint::TimerMode::Repeated,std::chrono::milliseconds(40),[&] {
                try { if(verify_m1){dashboard_driver.refresh();m1_contract->advance(dashboard_driver);} else if(verify) contract->advance(driver); else if(verify_dashboard) { dashboard_driver.refresh(); dashboard_contract->advance(dashboard_driver); } else {editor_driver.pump();editor_contract->advance(editor_driver);} if(verify_m1?m1_contract->complete:verify?contract->complete:verify_dashboard?dashboard_contract->complete:editor_contract->complete) { steps.stop(); slint::quit_event_loop(); } }
                catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; exit_code=1; steps.stop(); slint::quit_event_loop(); }
            });
        });
    }
    if(smoke) {
        slint::Timer::single_shot(std::chrono::milliseconds(200),[&] {
            if(app->get_screen()==0) {
                app->set_volume(75); app->set_notifications(false); app->set_language("한국어");
                app->set_username(""); app->invoke_save_requested();
                if(!app->get_invalid() || app->get_save_count()!=0) exit_code=2;
                app->set_username("홍길동"); app->set_dark(false); app->invoke_save_requested();
                if(app->get_invalid() || app->get_save_count()!=1) exit_code=3;
            }
        });
        slint::Timer::single_shot(std::chrono::milliseconds(700),[&] {
            auto image=app->window().take_snapshot();
            if(!image) exit_code=4;
            else {
                std::ofstream f(argv[2],std::ios::binary);
                f<<"P6\n"<<image->width()<<' '<<image->height()<<"\n255\n";
                for(const auto& pixel:*image) { f.put(static_cast<char>(pixel.r)); f.put(static_cast<char>(pixel.g)); f.put(static_cast<char>(pixel.b)); }
                if(!f) exit_code=5;
            }
            std::cout<<"{\"ui_fixture\":"<<(exit_code==0?"true":"false")<<",\"injection\":\"generated properties and callback\",\"os_ime_tested\":false,\"gpu_ms\":null}\n";
            slint::quit_event_loop();
        });
    }
    app->run(); if(runtime_idle)idle_counters->finish(runtime_probe&&runtime_probe->complete&&exit_code==0); return (runtime_idle&&(!runtime_probe||!runtime_probe->complete)) || (runtime_list&&!list_probe->complete) || (runtime_startup&&!runtime_probe->complete) || (verify_m1 && !m1_contract->complete) || (verify && !contract->complete) || (verify_dashboard && !dashboard_contract->complete) || (verify_editor && !editor_contract->complete)?1:exit_code;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
