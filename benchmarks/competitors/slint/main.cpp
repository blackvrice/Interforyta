#include "app.h"
#include <graphics-ui/research/fixtures.hpp>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
int main(int argc,char** argv) try {
    auto app=App::create();
    const bool smoke=argc>=3 && std::string_view(argv[1])=="--smoke";
    if(argc>3) app->set_screen(std::stoi(argv[3]));
    auto items=std::make_shared<slint::VectorModel<slint::SharedString>>();
    if(app->get_screen()==1) for(int i=0;i<100000;++i) items->push_back(slint::SharedString("Item "+std::to_string(i)));
    app->set_items(items);
    app->on_save_requested([&] {
        graphics_ui::research::SettingsModel model;
        model.username=app->get_username().data(); model.volume=static_cast<int>(app->get_volume());
        app->set_invalid(!model.valid());
        if(model.valid()) app->set_save_count(app->get_save_count()+1);
    });
    int exit_code=0;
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
    app->run(); return exit_code;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
