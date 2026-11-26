#include <windows.h>
#include <psapi.h>
#include <graphics/Graphics.hpp>
#include <array>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <type_traits>

template<class T> T must(gfx::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}
int main(int argc,char**argv) try {
    const bool validation=argc==2 && std::string_view(argv[1])=="on";
    auto adapters=must(gfx::enumerateAdapters());
    auto adapter=std::ranges::find_if(adapters,[](const auto& item){return !item.softwareAdapter && item.name.find("Intel")!=std::string::npos;});
    if(adapter==adapters.end()) throw std::runtime_error("No Intel hardware D3D12 adapter");
    gfx::DeviceDesc desc; desc.validation=validation; desc.adapter=adapter->id; auto device=must(gfx::createDevice(desc));
    HWND hwnd=CreateWindowExW(0,L"STATIC",L"Resize probe",WS_OVERLAPPED,0,0,640,480,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!hwnd) throw std::runtime_error("Create hidden window");
    struct Window { HWND hwnd; ~Window(){DestroyWindow(hwnd);} } host{hwnd};
    auto swap=must(device->createSwapChain({gfx::SurfaceKind::Win32,hwnd},{512,384,2,false}));
    std::cout<<"{\"adapter\":\""<<device->caps().adapterName<<"\",\"validation\":"<<std::boolalpha<<validation<<",\"fingerprint\":\""<<gfx::buildFingerprint()<<"\"}"<<std::endl;
    for(int i=1;i<=400;++i) {
        const std::array dims{std::pair{512u,384u},std::pair{576u,424u},std::pair{328u,190u}};
        auto [w,h]=dims[i%3]; must(swap->resize(w,h));
        if(i==40||i%100==0){auto s=must(device->resourceStatistics()); PROCESS_MEMORY_COUNTERS_EX m{};m.cb=sizeof(m);
            if(!GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),sizeof(m))) throw std::runtime_error("Read memory");
            std::cout<<"{\"iteration\":"<<i<<",\"private_bytes\":"<<m.PrivateUsage<<",\"resources\":"<<s.uniqueResources<<",\"pending\":"<<s.pendingSubmissions<<"}"<<std::endl;
        }
    }
    swap.reset();must(device->queue().waitIdle());if(validation && must(device->validationErrorCount()))throw std::runtime_error("Validation errors");return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}

