#include <windows.h>
#include <psapi.h>
#include <graphics/Graphics.hpp>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <type_traits>

template<class T> T must(gfx::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}
std::uint64_t memory() {
    PROCESS_MEMORY_COUNTERS_EX counts{};
    counts.cb = sizeof(counts);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counts), sizeof(counts)))
        throw std::runtime_error("Read process memory");
    return counts.PrivateUsage;
}
int main(int argc, char** argv) try {
    if (argc != 4) throw std::runtime_error("mode / adapter / validation");
    const std::string_view mode=argv[1], adapter=argv[2], validation=argv[3];
    auto device=must(gfx::createDevice({gfx::Backend::D3D12, validation=="on", adapter=="warp"}));
    std::unique_ptr<gfx::CommandList> reused;
    if (mode=="reuse" || mode=="clear-reuse") reused=must(device->createCommandList());
    std::cout << "{\"mode\":\"" << mode << "\",\"adapter\":\"" << device->caps().adapterName << "\",\"validation\":\"" << validation << "\",\"fingerprint\":\"" << gfx::buildFingerprint() << "\"}" << std::endl;
    auto sample=[&](int index) {
        const auto stats=must(device->resourceStatistics());
        const auto bytes=memory();
        std::cout << "{\"iteration\":" << index << ",\"private_bytes\":" << bytes << ",\"resources\":" << stats.uniqueResources << ",\"allocated_bytes\":" << stats.resourceAllocationBytes << ",\"pending\":" << stats.pendingSubmissions << "}" << std::endl;
        if (stats.pendingSubmissions) throw std::runtime_error("Unexpected pending work");
        return bytes;
    };
    std::uint64_t baseline{};
    for(int i=0;i<400;++i) {
        if (mode=="texture") {
            auto target=must(device->createTexture({512,384,gfx::Format::RGBA8UNorm,true}));
        } else {
            auto own=reused ? nullptr : must(device->createCommandList());
            auto& commands=reused ? *reused : *own;
            must(commands.begin());
            if (mode=="clear-new" || mode=="clear-reuse") {
                auto target=must(device->createTexture({512,384,gfx::Format::RGBA8UNorm,true}));
                must(commands.transition(target,gfx::ResourceState::RenderTarget));
                must(commands.beginRenderPass(target,{0,0,0,1}));
                must(commands.endRenderPass());
            }
            must(commands.end());
            must(device->queue().wait(must(device->queue().submit(commands))));
        }
        if (i==39) baseline=sample(i+1);
        else if (i==99 || (i+1)%100==0) {
            auto bytes=sample(i+1);
            if (bytes>baseline+128ULL*1024*1024) { std::cout << "diagnostic safety cap" << std::endl; break; }
        }
    }
    reused.reset();
    must(device->queue().waitIdle()); sample(401);
    if (validation=="on" && must(device->validationErrorCount())) throw std::runtime_error("Validation errors");
    return 0;
} catch (const std::exception& error) { std::cerr << error.what()<<std::endl; return 1; }
