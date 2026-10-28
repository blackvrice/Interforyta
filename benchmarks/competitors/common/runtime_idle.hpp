#pragma once
#include "runtime_startup.hpp"
#include <atomic>
#include <memory>
#include <cstddef>

namespace experiment {
struct RuntimeIdleOptions {
    bool enabled=false;
    std::string mapping;
    DWORD controller=0;
    RuntimeIdleOptions(int argc,char** argv){
        enabled=argc>=2&&std::string_view(argv[1])=="--runtime-idle";
        if(!enabled)return;
        if(argc!=5||!std::string_view(argv[3]).starts_with("Local\\GraphicsUI-R3-"))throw std::runtime_error("R3 requires prefix, owned mapping and controller PID");
        mapping=argv[3];controller=static_cast<DWORD>(std::stoul(argv[4]));
        if(!controller||controller==GetCurrentProcessId())throw std::runtime_error("Invalid R3 controller PID");
    }
};
struct alignas(64) IdleCounterData {
    std::uint64_t magic=0x47554949444c4531ULL,schema=1,pid=GetCurrentProcessId();
    std::atomic<std::uint64_t> renders{0},awake{0},ready{0};
    std::uint64_t awake_supported=0,render_supported=1;
    std::atomic<std::uint64_t> messages{0};
    std::uint64_t gui_thread=GetCurrentThreadId(),focus_granted=0;
};
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
static_assert(offsetof(IdleCounterData,renders)==24&&offsetof(IdleCounterData,messages)==64&&offsetof(IdleCounterData,gui_thread)==72);
inline thread_local IdleCounterData* idle_thread_counters=nullptr;
inline LRESULT CALLBACK idle_message_hook(int code,WPARAM removed,LPARAM message){
    if(code==HC_ACTION&&removed==PM_REMOVE&&idle_thread_counters)idle_thread_counters->messages.fetch_add(1,std::memory_order_relaxed);
    return CallNextHookEx(nullptr,code,removed,message);
}
class RuntimeIdleCounters {
    HANDLE mapping_{};
    HHOOK hook_{};
    std::string prefix_,framework_;
    DWORD controller_{};
public:
    IdleCounterData* data=nullptr;
    int render_notifier_error=-1;
    RuntimeIdleCounters(const RuntimeIdleOptions& options,std::string prefix,std::string framework):prefix_(std::move(prefix)),framework_(std::move(framework)),controller_(options.controller){
        if(std::filesystem::exists(prefix_+"-idle.json")||std::filesystem::exists(prefix_+"-startup.json"))throw std::runtime_error("R3 output exists");
        std::wstring name(options.mapping.begin(),options.mapping.end());
        mapping_=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name.c_str());
        if(!mapping_)throw std::runtime_error("R3 controller mapping unavailable");
        void* memory=MapViewOfFile(mapping_,FILE_MAP_ALL_ACCESS,0,0,4096);
        if(!memory){CloseHandle(mapping_);throw std::runtime_error("R3 mapping view failed");}
        data=std::construct_at(static_cast<IdleCounterData*>(memory));
        idle_thread_counters=data;
        hook_=SetWindowsHookExW(WH_GETMESSAGE,idle_message_hook,nullptr,GetCurrentThreadId());
        if(!hook_){idle_thread_counters=nullptr;UnmapViewOfFile(data);CloseHandle(mapping_);throw std::runtime_error("R3 GUI message hook failed");}
    }
    ~RuntimeIdleCounters(){if(hook_)UnhookWindowsHookEx(hook_);idle_thread_counters=nullptr;if(data)UnmapViewOfFile(data);if(mapping_)CloseHandle(mapping_);}
    void render(){data->renders.fetch_add(1,std::memory_order_relaxed);}
    void gui_awake(){data->awake.fetch_add(1,std::memory_order_relaxed);}
    void ready(){
        if(data->ready.load(std::memory_order_relaxed))return;
        data->focus_granted=AllowSetForegroundWindow(controller_)?1:0;
        data->ready.store(1,std::memory_order_release);
        std::cout<<"GRAPHICSUI_IDLE_READY_V1\n"<<std::flush;
    }
    void finish(bool passed){
        std::ofstream f(prefix_+"-idle.json");
        f<<"{\"schema_version\":1,\"framework\":"<<std::quoted(framework_)<<",\"complete\":"<<(passed?"true":"false")
         <<",\"pid\":"<<data->pid<<",\"gui_thread\":"<<data->gui_thread<<",\"message_dequeues\":"<<data->messages.load()
         <<",\"render_hooks\":"<<data->renders.load()<<",\"qt_gui_awake\":"<<data->awake.load()
         <<",\"render_supported\":"<<data->render_supported<<",\"awake_supported\":"<<data->awake_supported
         <<",\"render_notifier_error\":"<<render_notifier_error<<",\"os_thread_wakeups\":null,\"gpu_ms\":null}\n";
        if(!f)throw std::runtime_error("R3 final metadata write failed");
    }
};
}
