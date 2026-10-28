#pragma once
#include "dashboard_contract.hpp"
#include <windows.h>
#include <filesystem>
#include <iostream>

namespace experiment {
using RuntimeClock=std::chrono::steady_clock;
inline bool runtime_visible_window() {
    bool found=false;
    EnumWindows([](HWND window,LPARAM value)->BOOL {
        DWORD pid=0;GetWindowThreadProcessId(window,&pid);RECT client{};
        if(pid==GetCurrentProcessId()&&IsWindowVisible(window)&&GetClientRect(window,&client)
            &&client.right>=640&&client.bottom>=500)*reinterpret_cast<bool*>(value)=true;
        return TRUE;
    },reinterpret_cast<LPARAM>(&found));
    return found;
}
struct RuntimeStartup {
    RuntimeClock::time_point entry;
    std::string prefix,framework,last_error="waiting for visible window and fixture";
    int stage=0,ticks=0;
    bool complete=false;
    RuntimeStartup(RuntimeClock::time_point start,std::string path,std::string name):entry(start),prefix(std::move(path)),framework(std::move(name)){}
    template<class D>void advance(D& driver) {
        ++ticks;
        if(RuntimeClock::now()-entry>std::chrono::seconds(15))throw std::runtime_error("R1 deadline: "+last_error);
        if(!runtime_visible_window())return;
        DashboardView view;
        try{view=driver.dashboard_view();}catch(const std::exception& e){last_error=e.what();return;}
        if(stage==0){
            last_error="initial M1 loading fixture";
            if(!view.m1||!view.loading||view.width!=1440||view.height!=900)return;
            driver.dashboard_click("ready");stage=1;return;
        }
        last_error="ready M1 fixture, bounded rows and latency binding";
        if(!view.ready||!view.dark||view.width!=1440||view.height!=900||view.columns!=4||!view.sidebar
            ||view.body_px!=18||view.medium_px!=20||view.component_instances!=4||view.count!=100000
            ||view.rows<1||view.rows>20||view.cards.size()!=4)return;
        for(int i=0;i<3;++i)if(view.cards[i]!=df::cards[i])return;
        if(stage==1){
            if(view.latency_ms!=24||view.cards[3]!="Latency: 24 ms")return;
            driver.dashboard_click("latency");stage=2;return;
        }
        if(view.latency_ms!=42||view.cards[3]!="Latency: 42 ms")return;
        const double ready_ms=std::chrono::duration<double,std::milli>(RuntimeClock::now()-entry).count();
        std::cout<<"GRAPHICSUI_RUNTIME_READY_V1\n"<<std::flush;
        // Readback is outside the ready interval; a failed capture still invalidates the sample.
        driver.dashboard_capture(prefix+"-ready");
        if(std::filesystem::exists(prefix+"-startup.json"))throw std::runtime_error("R1 output already exists");
        std::ofstream file(prefix+"-startup.json");
        file<<"{\"schema_version\":1,\"case_id\":\"r1-launch-to-observed-update-v1\",\"framework\":"<<std::quoted(framework)
            <<",\"complete\":true,\"host_entry_to_observed_ms\":"<<std::setprecision(12)<<ready_ms
            <<",\"ticks\":"<<ticks<<",\"native_visible\":true,\"width\":"<<view.width<<",\"height\":"<<view.height
            <<",\"model_latency_ms\":"<<view.latency_ms<<",\"shown_latency\":"<<std::quoted(view.cards[3])
            <<",\"rows\":"<<view.rows<<",\"count\":"<<view.count<<",\"body_px\":"<<view.body_px
            <<",\"columns\":"<<view.columns<<",\"medium_px\":"<<view.medium_px<<",\"component_instances\":"<<view.component_instances
            <<",\"capture_after_marker\":true,\"gpu_ms\":null,\"ttfi_ms\":null,\"input_to_display_ms\":null}\n";
        if(!file)throw std::runtime_error("R1 evidence write failed");
        complete=true;
    }
};
}
