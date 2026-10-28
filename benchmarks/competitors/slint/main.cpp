#include "app.h"
#include <graphics-ui/research/fixtures.hpp>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include "../common/settings_contract.hpp"
#include "../common/dashboard_contract.hpp"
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
    int begin=-1,end=-1,updated=-2;
    void refresh() {
        auto& app=input.app;
        auto range=graphics_ui::research::visible_range(experiment::df::count,-app->get_dashboard_scroll(),experiment::df::viewport_height,experiment::df::row_height,experiment::df::overscan);
        if(begin==int(range.begin) && end==int(range.end) && updated==state.updated_index) return;
        begin=int(range.begin); end=int(range.end); updated=state.updated_index;
        auto rows=std::make_shared<slint::VectorModel<DashboardRow>>();
        for(int i=begin;i<end;++i) { DashboardRow row; row.id=i; row.label=slint::SharedString(state.label(i)); rows->push_back(row); }
        app->set_dashboard_rows(rows);
    }
    void action(const std::string& name) {
        auto& app=input.app;
        if(name=="end") app->set_dashboard_scroll(-float(experiment::df::count*experiment::df::row_height-experiment::df::viewport_height));
        else if(name=="top") app->set_dashboard_scroll(0);
        else if(name=="update") { state.update(); refresh(); }
        else if(name=="theme") { state.dark=!state.dark; app->set_dark(state.dark); }
        else { state.state=name=="retry"?"ready":name; app->set_load_state(slint::SharedString(state.state)); }
        refresh();
    }
    experiment::DashboardView dashboard_view() const {
        auto& app=input.app; experiment::DashboardView v;
        v.width=app->invoke_dashboard_window_width(); v.height=app->invoke_dashboard_window_height();
        v.count=app->get_dashboard_count(); v.columns=app->invoke_dashboard_columns(); v.sidebar=app->invoke_dashboard_sidebar_visible();
        v.ready=app->get_load_state()=="ready"; v.loading=app->get_load_state()=="loading"; v.error=app->get_load_state()=="error";
        v.selected=app->get_dashboard_selected(); v.dark=app->get_dark();
        if(v.ready) {
            auto cards=app->get_dashboard_cards(); for(std::size_t i=0;i<cards->row_count();++i) v.cards.emplace_back(cards->row_data(i)->data());
            auto chart=app->get_dashboard_chart(); for(std::size_t i=0;i<chart->row_count();++i) v.chart.push_back(*chart->row_data(i));
            auto rows=app->get_dashboard_rows(); v.rows=int(rows->row_count());
            if(v.rows) { auto first=*rows->row_data(0),last=*rows->row_data(v.rows-1); v.first=first.id; v.last=last.id; v.last_label=last.label.data();
                auto r=app->invoke_dashboard_list_rect(); v.last_rect={r.x,r.y+last.id*experiment::df::row_height+app->get_dashboard_scroll(),r.w,float(experiment::df::row_height)}; }
        }
        return v;
    }
    void dashboard_click(const std::string& name) {
        auto v=dashboard_view(); float x=experiment::dashboard_x(float(v.width)),y=64,w=100;
        if(name=="theme") { x=float(v.width-170); y=24; w=146; }
        else if(name=="ready") x+=108;
        else if(name=="error") x+=216;
        else if(name=="retry") { y=160; w=120; }
        else if(name=="top"||name=="end"||name=="update") { y=experiment::dashboard_chart_y(float(v.width))+96; x+=name=="top"?0:name=="end"?88:176; w=name=="update"?160:80; }
        input.pointer(x+w/2,y+16);
    }
    void dashboard_select_last() { auto r=dashboard_view().last_rect; input.pointer(r.x+50,r.y+r.h/2); }
    void dashboard_resize(int w,int h) { input.app->window().set_size(slint::LogicalSize({float(w),float(h)})); }
    void dashboard_capture(const std::string& path) { input.capture(path); }
};
}
int main(int argc,char** argv) try {
    auto app=App::create();
    app->set_dark_tokens(theme(experiment::style::dark_palette)); app->set_light_tokens(theme(experiment::style::light_palette));
    Driver driver{app};
    DashboardDriver dashboard_driver{driver};
    auto cards=std::make_shared<slint::VectorModel<slint::SharedString>>(); for(auto s:experiment::df::cards) cards->push_back(slint::SharedString(std::string(s)));
    auto chart=std::make_shared<slint::VectorModel<int>>(); for(int p:experiment::df::chart) chart->push_back(p);
    app->set_dashboard_cards(cards); app->set_dashboard_chart(chart); app->set_dashboard_count(experiment::df::count);
    app->set_dashboard_row_height(experiment::df::row_height); app->set_dashboard_viewport_height(experiment::df::viewport_height);
    app->on_dashboard_scrolled([&] { dashboard_driver.refresh(); });
    app->on_dashboard_action([&](slint::SharedString name) { dashboard_driver.action(name.data()); });
    app->on_dashboard_select([&](int id) { dashboard_driver.state.selected=id; app->set_dashboard_selected(id); });
    dashboard_driver.refresh();
    const bool smoke=argc>=3 && std::string_view(argv[1])=="--smoke";
    if(argc>3) app->set_screen(std::stoi(argv[3]));
    app->on_save_requested([&] {
        auto model=driver.model(); app->set_invalid(!model.save()); app->set_save_count(model.save_count);
    });
    int exit_code=0;
    const bool verify=argc>=3 && std::string_view(argv[1])=="--verify-settings";
    const bool verify_dashboard=argc>=3 && std::string_view(argv[1])=="--verify-dashboard";
    if(verify_dashboard || (argc>=2 && std::string_view(argv[1])=="--dashboard")) { app->set_screen(1); app->set_load_state("loading"); }
    std::unique_ptr<experiment::SettingsContract> contract;
    std::unique_ptr<experiment::DashboardContract> dashboard_contract;
    slint::Timer steps;
    if(verify || verify_dashboard) {
        if(verify) contract=std::make_unique<experiment::SettingsContract>(argv[2],"slint");
        else dashboard_contract=std::make_unique<experiment::DashboardContract>(argv[2],"slint","custom bounded window model + Slint Flickable; delegate input count");
        slint::Timer::single_shot(std::chrono::milliseconds(250),[&] {
            app->window().dispatch_window_active_changed_event(true);
            steps.start(slint::TimerMode::Repeated,std::chrono::milliseconds(40),[&] {
                try { if(verify) contract->advance(driver); else { dashboard_driver.refresh(); dashboard_contract->advance(dashboard_driver); } if(verify?contract->complete:dashboard_contract->complete) { steps.stop(); slint::quit_event_loop(); } }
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
    app->run(); return (verify && !contract->complete) || (verify_dashboard && !dashboard_contract->complete)?1:exit_code;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
