#include "app.h"
#include <graphics-ui/research/fixtures.hpp>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include "../common/settings_contract.hpp"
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
}
int main(int argc,char** argv) try {
    auto app=App::create();
    app->set_dark_tokens(theme(experiment::style::dark_palette)); app->set_light_tokens(theme(experiment::style::light_palette));
    Driver driver{app};
    const bool smoke=argc>=3 && std::string_view(argv[1])=="--smoke";
    if(argc>3) app->set_screen(std::stoi(argv[3]));
    auto items=std::make_shared<slint::VectorModel<slint::SharedString>>();
    if(app->get_screen()==1) for(int i=0;i<100000;++i) items->push_back(slint::SharedString("Item "+std::to_string(i)));
    app->set_items(items);
    app->on_save_requested([&] {
        auto model=driver.model(); app->set_invalid(!model.save()); app->set_save_count(model.save_count);
    });
    int exit_code=0;
    const bool verify=argc>=3 && std::string_view(argv[1])=="--verify-settings";
    std::unique_ptr<experiment::SettingsContract> contract;
    slint::Timer steps;
    if(verify) {
        contract=std::make_unique<experiment::SettingsContract>(argv[2],"slint");
        slint::Timer::single_shot(std::chrono::milliseconds(250),[&] {
            app->window().dispatch_window_active_changed_event(true);
            steps.start(slint::TimerMode::Repeated,std::chrono::milliseconds(40),[&] {
                try { contract->advance(driver); if(contract->complete) { steps.stop(); slint::quit_event_loop(); } }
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
    app->run(); return verify && !contract->complete?1:exit_code;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
