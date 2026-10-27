#include <graphics/Graphics.hpp>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>
namespace {
template<class T> T require(gfx::Result<T> r) { if(!r) throw std::runtime_error(r.error().message); return std::move(*r); }
void require(gfx::Result<void> r) { if(!r) throw std::runtime_error(r.error().message); }
}
int main(int argc,char** argv) try {
    gfx::DeviceDesc desc{};
    std::string output="sdk-quad.ppm";
    for(int i=1;i<argc;++i) {
        if(std::string_view(argv[i])=="--warp") desc.softwareAdapter=true;
        else if(std::string_view(argv[i])=="--validation") desc.validation=true;
        else output=argv[i];
    }
    auto device=require(gfx::createDevice(desc));
    constexpr std::string_view shader=R"(
float4 VS(uint id:SV_VertexID):SV_Position {
    float2 p[6]={float2(-.5,.5),float2(.5,.5),float2(.5,-.5),float2(-.5,.5),float2(.5,-.5),float2(-.5,-.5)};
    return float4(p[id],0,1);
}
float4 PS():SV_Target0 { return float4(1,0,0,1); }
)";
    auto vs=require(gfx::compileHlsl(shader,"VS",gfx::ShaderStage::Vertex));
    auto ps=require(gfx::compileHlsl(shader,"PS",gfx::ShaderStage::Fragment));
    auto pipeline=require(device->createGraphicsPipeline({vs,ps}));
    auto target=require(device->createTexture({64,64,gfx::Format::RGBA8UNorm,true}));
    auto footprint=target->footprint();
    auto readback=require(device->createBuffer({footprint.size,gfx::Memory::Readback}));
    auto commands=require(device->createCommandList());
    require(commands->begin());
    bool timestamps=device->caps().timestampQueries;
    if(timestamps) require(commands->writeTimestamp(0));
    require(commands->transition(target,gfx::ResourceState::RenderTarget));
    require(commands->beginRenderPass(target,{0,0,0,1}));
    require(commands->setPipeline(pipeline)); require(commands->setScissor(20,20,24,24));
    require(commands->draw(6)); require(commands->endRenderPass());
    if(timestamps) { require(commands->writeTimestamp(1)); require(commands->resolveTimestamps()); }
    require(commands->transition(target,gfx::ResourceState::CopySource));
    require(commands->copyTextureToBuffer(target,readback)); require(commands->end());
    auto fence=require(device->queue().submit(*commands));
    // Drop application ownership while queued work still depends on these resources.
    target.reset(); pipeline.reset();
    require(device->queue().wait(fence));
    auto pixels=require(readback->read(0,footprint.size));
    std::ofstream image(output,std::ios::binary); image<<"P6\n64 64\n255\n";
    for(unsigned y=0;y<64;++y) for(unsigned x=0;x<64;++x) {
        auto offset=static_cast<std::size_t>(y)*footprint.rowPitch+x*4;
        bool red=x>=20 && x<44 && y>=20 && y<44;
        unsigned expected[]={red?255u:0u,0,0,255};
        for(unsigned c=0;c<4;++c) if(std::to_integer<unsigned>(pixels[offset+c])!=expected[c])
            throw std::runtime_error("Full-image scissor/reference mismatch");
        image.write(reinterpret_cast<const char*>(pixels.data()+offset),3);
    }
    if(!image) throw std::runtime_error("Image write failed");
    std::cout<<"{\"adapter\":"<<std::quoted(device->caps().adapterName)<<",\"sdk_fingerprint\":"<<std::quoted(std::string(gfx::buildFingerprint()))<<",\"pixels_verified\":4096,\"gpu_ms\":";
    if(timestamps) std::cout<<require(commands->elapsedGpuMilliseconds()); else std::cout<<"null";
    commands.reset(); readback.reset(); require(device->queue().waitIdle());
    auto stats=require(device->resourceStatistics());
    if(stats.uniqueResources!=0 || stats.pendingSubmissions!=0) throw std::runtime_error("SDK resources retained after completion");
    std::cout<<",\"resources_after_release\":"<<stats.uniqueResources<<",\"validation_errors\":";
    if(desc.validation) {
        auto errors=require(device->validationErrorCount()); std::cout<<errors;
        if(errors) throw std::runtime_error("SDK validation errors");
    } else std::cout<<"null";
    std::cout<<"}\n"; return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
