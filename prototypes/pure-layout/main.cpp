#include "layout.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#endif
namespace l=graphics_ui::pure_layout;
namespace pc=graphics_ui::prototype_contract;
using Clock=std::chrono::steady_clock;
double elapsed(Clock::time_point start){return std::chrono::duration<double,std::milli>(Clock::now()-start).count();}
void tree(std::ostream& out,const l::Tree& n){
    out<<"{\"id\":";pc::detail::string(out,n->id);out<<",\"version\":"<<n->version<<",\"kind\":";pc::detail::string(out,n->kind);out<<",\"text\":";pc::detail::string(out,n->text);
    out<<",\"visible\":"<<(n->visible?"true":"false")<<",\"padding\":"<<n->padding<<",\"gap\":"<<n->gap<<",\"min_width\":"<<n->min_width<<",\"max_width\":"<<n->max_width<<",\"wrap\":"<<(n->wrap?"true":"false")<<",\"children\":";
    pc::detail::array(out,n->children,[&](const auto& c){tree(out,c);});out<<'}';
}
void boxes(std::ostream& out,const std::vector<l::Box>& values){pc::detail::array(out,values,[&](const auto& box){out<<"{\"id\":";pc::detail::string(out,box.id);out<<",\"bounds\":";pc::detail::rect(out,box.bounds);out<<'}';});}
std::string encode(const std::vector<l::Box>& values){std::ostringstream out;boxes(out,values);return out.str();}
std::string fingerprint(std::string_view raw){std::uint64_t hash=14695981039346656037ull;for(unsigned char c:raw)hash=(hash^c)*1099511628211ull;std::ostringstream out;out<<std::hex<<std::setfill('0')<<std::setw(16)<<hash;return out.str();}
void self_test(){
    auto root=l::initial(8);l::validate(root);l::Layout engine;auto measure=engine.measure(root,900);std::vector<l::Box> old;engine.place(root,*measure,0,0,old);const auto retained=encode(old);
    const auto same=engine.measure(root,900);
#ifdef GUI_PURE_LAYOUT_CACHED
    l::require(same==measure);
#else
    l::require(same!=measure);
#endif
    int width=900;const auto before=root;l::require(l::mutate(root,width,"reject_gap",8)=="rejected-update"&&root==before);
    l::mutate(root,width,"change_title",8);l::require(root!=before&&root->children[0]==before->children[0]&&root->children.back()!=before->children.back());
    engine.prune();const auto updated=engine.measure(root,900);l::require(updated!=measure&&encode(old)==retained);
    auto bad=std::make_shared<l::Node>(*root);bad->children.push_back(bad->children.front());bool failed=false;try{l::validate(bad);}catch(const std::invalid_argument&){failed=true;}l::require(failed);
    bad=std::make_shared<l::Node>(*root);bad->max_width=bad->min_width-1;failed=false;try{l::validate(bad);}catch(const std::invalid_argument&){failed=true;}l::require(failed);
    auto empty=std::make_shared<l::Node>();empty->id="empty";empty->kind="column";empty->padding=6;empty->min_width=50;empty->max_width=60;
    l::validate(empty);auto clamped=engine.measure(empty,20);l::require(clamped->width==50&&clamped->height==12);clamped=engine.measure(empty,100);l::require(clamped->width==60);
    // Cached measurements may outlive sources without retaining immutable source nodes.
    std::vector<std::weak_ptr<const l::Node>> weak;
    {
        auto scoped=l::initial(8);std::function<void(const l::Tree&)> remember=[&](const auto& n){weak.push_back(n);for(const auto& child:n->children)remember(child);};remember(scoped);
        auto result=engine.measure(scoped,899);(void)result;
    }
    l::require(std::all_of(weak.begin(),weak.end(),[](const auto& n){return n.expired();}));engine.prune();engine.clear();l::require(engine.entries()==0&&encode(old)==retained);
    std::cout<<"Pure layout immutable path sharing, cache identity/width invalidation, rejected edit rollback, min/max/empty tree, old boxes and weak source release passed\n";
}
struct Affinity{bool supported=false,applied=false;std::string mask,previous;};
Affinity affinity(){
    Affinity result;
#ifdef _WIN32
    result.supported=true;DWORD_PTR process_mask{},system_mask{};
    if(!GetProcessAffinityMask(GetCurrentProcess(),&process_mask,&system_mask)||process_mask==0)throw std::runtime_error("Cannot read native layout process affinity");
    const auto selected=process_mask&(~process_mask+1);if(!SetProcessAffinityMask(GetCurrentProcess(),selected))throw std::runtime_error("Cannot pin native layout process affinity");
    DWORD_PTR current{},system{};l::require(GetProcessAffinityMask(GetCurrentProcess(),&current,&system)&&current==selected);
    result.applied=true;result.mask=std::to_string(static_cast<std::uint64_t>(selected));result.previous=std::to_string(static_cast<std::uint64_t>(process_mask));
#endif
    return result;
}
int main(int argc,char** argv)try{
    if(argc==2&&std::string_view(argv[1])=="--self-test"){self_test();return 0;}
    l::require(argc==2||argc==3);const int size=std::stoi(argv[1]);l::require(std::to_string(size)==argv[1]);const bool check=argc==3;
    if(check)l::require(std::string_view(argv[2])=="--check");
#ifdef GUI_PURE_LAYOUT_COUNTS
    l::require(check);constexpr bool instrumented=true;
#else
    constexpr bool instrumented=false;
#endif
#ifdef GUI_PURE_LAYOUT_CACHED
    constexpr auto mode="cached";
#else
    constexpr auto mode="full";
#endif
    const auto pin=affinity();const int warmup=check?0:l::input::warmup_cycles,cycles=check?1:warmup+l::input::sample_cycles;
    std::vector<std::string> samples,witnesses;std::size_t expired=0;
    for(int cycle=0;cycle<cycles;++cycle){
        auto start=Clock::now();auto root=l::initial(size);l::validate(root);const auto construct_ms=elapsed(start);int width=l::input::wide_width;l::Layout engine;
        std::weak_ptr<const l::Node> final_source;std::vector<std::string> events;
        for(const auto& event:l::input::events){
            start=Clock::now();const auto status=l::mutate(root,width,event,size);const auto staging_ms=elapsed(start);engine.counts={};
            start=Clock::now();engine.prune();const auto prune_ms=elapsed(start);
            start=Clock::now();auto measurement=engine.measure(root,width);const auto measure_ms=elapsed(start);
            std::vector<l::Box> output;start=Clock::now();engine.place(root,*measurement,0,0,output);const auto place_ms=elapsed(start);
            const auto encoded=encode(output);const auto digest=fingerprint(encoded);const auto c=engine.counts;
            std::ostringstream row;row<<std::setprecision(12)<<"{\"event\":";pc::detail::string(row,event);row<<",\"status\":";pc::detail::string(row,status);
            row<<",\"staging_ms\":"<<staging_ms<<",\"cache_prune_ms\":"<<prune_ms<<",\"measure_ms\":"<<measure_ms<<",\"place_ms\":"<<place_ms<<",\"boxes\":"<<output.size()<<",\"box_fnv1a64\":";pc::detail::string(row,digest);row<<",\"cache_entries\":"<<engine.entries()<<",\"counts\":";
            if constexpr(instrumented)row<<"{\"requests\":"<<c.requests<<",\"measured\":"<<c.measured<<",\"hits\":"<<c.hits<<",\"pruned\":"<<c.pruned<<",\"placed\":"<<c.placed<<'}';else row<<"null";
            row<<'}';events.push_back(row.str());
            if(cycle==0){std::ostringstream witness;witness<<"{\"event\":";pc::detail::string(witness,event);witness<<",\"status\":";pc::detail::string(witness,status);witness<<",\"available_width\":"<<width<<",\"tree\":";tree(witness,root);witness<<",\"boxes\":"<<encoded<<",\"box_fnv1a64\":";pc::detail::string(witness,digest);witness<<'}';witnesses.push_back(witness.str());}
        }
        final_source=root;start=Clock::now();root.reset();engine.clear();const auto teardown_ms=elapsed(start);l::require(final_source.expired()&&engine.entries()==0);++expired;
        std::ostringstream row;row<<std::setprecision(12)<<"{\"cycle\":"<<cycle<<",\"warmup\":"<<(cycle<warmup?"true":"false")<<",\"construct_ms\":"<<construct_ms<<",\"teardown_ms\":"<<teardown_ms<<",\"final_cache_entries\":0,\"source_expired\":true,\"events\":";
        pc::detail::array(row,events,[&](const auto& item){row<<item;});row<<'}';samples.push_back(row.str());
    }
    std::cout<<"{\"schema_version\":1,\"case_id\":\"p2-pure-layout-v1\",\"protocol_sha256\":";pc::detail::string(std::cout,l::input::protocol_sha256);std::cout<<",\"mode\":";pc::detail::string(std::cout,mode);
    std::cout<<",\"size\":"<<size<<",\"run_kind\":";pc::detail::string(std::cout,check?"check":"pilot");std::cout<<",\"instrumented\":"<<(instrumented?"true":"false")<<",\"affinity\":{\"supported\":"<<(pin.supported?"true":"false")<<",\"applied\":"<<(pin.applied?"true":"false")<<",\"mask\":";
    pc::detail::string(std::cout,pin.mask);std::cout<<",\"previous_mask\":";pc::detail::string(std::cout,pin.previous);std::cout<<"},\"samples\":";pc::detail::array(std::cout,samples,[&](const auto& row){std::cout<<row;});
    std::cout<<",\"witness_frames\":";pc::detail::array(std::cout,witnesses,[&](const auto& row){std::cout<<row;});std::cout<<",\"expired_sources\":"<<expired<<",\"final_cache_entries\":0}\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
