#include "row_history.hpp"
#include <array>
#include <iostream>
#include <optional>
#include <sstream>
#ifdef GUI_MODEL_MEMORY_OBSERVED
#include "allocation_observer.hpp"
namespace a=graphics_ui::allocation_study;
#else
#ifdef GUI_ALLOCATION_OBSERVER_STUDY
#error "Memory control must not link the allocation observer"
#endif
namespace a {
struct Operation {explicit Operation(const char*){}};
inline void begin(){} inline void finish(){}
}
#endif
#if !defined(GUI_MODEL_MEMORY_STUDY) || defined(GUI_ROW_STAGING_COUNTS) || defined(GUI_MODEL_COPY_COUNTS) || defined(GUI_DSL_SCOPE_COUNTS)
#error "Model memory hosts require private study flags and no copy/scope counters"
#endif
namespace h=graphics_ui::hybrid;
namespace rs=h::row_study;
namespace pc=graphics_ui::prototype_contract;
#ifdef GUI_ROW_STAGING_SHARED
using Model=rs::SharedModel;constexpr auto policy="shared-rows";
#else
using Model=rs::WholeModel;constexpr auto policy="whole-model";
#endif
using List=rs::List<Model>;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Phase {const char *name,*mutate,*capture,*evict,*observe;};
constexpr std::array value_phases={Phase{"initial",nullptr,"initial_capture",nullptr,"initial_observe"},Phase{"updated","updated_mutate","updated_capture","updated_evict","updated_observe"},Phase{"idle",nullptr,nullptr,nullptr,"idle_observe"}};
constexpr std::array structure_phases={Phase{"initial",nullptr,"initial_capture",nullptr,"initial_observe"},Phase{"inserted","inserted_mutate","inserted_capture","inserted_evict","inserted_observe"},Phase{"reversed","reversed_mutate","reversed_capture","reversed_evict","reversed_observe"},Phase{"erased","erased_mutate","erased_capture","erased_evict","erased_observe"},Phase{"cleared","cleared_mutate","cleared_capture","cleared_evict","cleared_observe"},Phase{"reinserted","reinserted_mutate","reinserted_capture","reinserted_evict","reinserted_observe"},Phase{"idle",nullptr,nullptr,nullptr,"idle_observe"}};
std::string title(bool long_text,const char* unit,const std::string& suffix,const std::string& short_text){if(!long_text)return short_text;std::string result;for(int i=0;i<64;++i)result+=unit;return result+suffix;}
std::vector<dynamic_input::Card> cards(int size,bool long_text){std::vector<dynamic_input::Card> result;for(int i=0;i<size;++i)result.push_back({"item-"+std::to_string(i),title(long_text,"가"," "+std::to_string(i),"Item "+std::to_string(i)),i});return result;}
dynamic_input::Event event(std::string op,std::string key={},std::string text={},int value=0,int index=0){return {"memory",std::move(op),std::move(key),std::move(text),{},value,index};}
dynamic_input::Event structure_event(const std::string& phase,bool long_text){
    if(phase=="inserted")return event("insert","added",title(long_text,"나"," added","Added"),24,1);
    if(phase=="reversed")return event("reverse");if(phase=="erased")return event("erase","added");
    if(phase=="cleared")return event("clear");if(phase=="reinserted")return event("insert","item-0",title(long_text,"다"," new","Item new"),2,0);
    throw std::invalid_argument("Unknown memory structure phase");
}
void data(std::ostream& out,const Model& model){out<<'[';for(std::size_t i=0;i<model.size();++i){if(i)out<<',';const auto& card=model.card(i);out<<"{\"id\":";pc::detail::string(out,card.id);out<<",\"title\":";pc::detail::string(out,card.title);out<<",\"value\":"<<card.value<<'}';}out<<']';}
#ifndef GUI_MODEL_MEMORY_OBSERVED
std::string wire(const pc::Frame& frame){std::ostringstream out;pc::detail::frame(out,frame);return out.str();}
pc::Frame replay(const Model& model,int step,const char* phase){auto style=std::make_shared<h::Styles>(GUI_HYBRID_DYNAMIC_STYLE,h::validate_dynamic_style);h::View<Model> view(model,std::move(style),rs::description<Model>);return view.frame(step,phase);}
#endif
template<class Phases> void run(int size,bool long_text,int limit,const Phases& phases) {
    std::vector<dynamic_input::Card> input;std::optional<Model> owner;std::optional<rs::History<Model>> history;
#ifndef GUI_MODEL_MEMORY_OBSERVED
    auto reference=std::make_unique<List>(cards(size,long_text));pc::Frame initial_frame;std::string initial_wire;
    unsigned reference_frames=0,replay_frames=0;
#endif
    a::begin();
    {a::Operation op("input_build");input=cards(size,long_text);}
    {a::Operation op("owner_construct");owner.emplace(std::move(input));}
    {a::Operation op("initial_validate");owner->validate();}
    {a::Operation op("input_release");std::vector<dynamic_input::Card>{}.swap(input);}
    {a::Operation op("history_reserve");history.emplace(limit);}
    std::cout<<"\"states\":[";
    const auto emit=[&](int step,bool destroyed){
        if(step)std::cout<<',';std::cout<<"{\"step\":"<<step<<",\"owner_destroyed\":"<<(destroyed?"true":"false")<<",\"current\":";
        if(owner)data(std::cout,*owner);else std::cout<<"null";
        std::cout<<",\"history\":[";bool first=true;for(const auto& entry:history->entries()){if(!first)std::cout<<',';first=false;std::cout<<"{\"step\":"<<entry.step<<",\"cards\":";data(std::cout,entry.model);std::cout<<'}';}
        std::cout<<"],\"current_frame\":";
#ifndef GUI_MODEL_MEMORY_OBSERVED
        if(owner){auto current=replay(*owner,step,phases[step].name);auto original=reference->frame(step,phases[step].name);++reference_frames;
            require(wire(current)==wire(original),"Isolated transaction/reference Frame differs");
            if(!step){initial_frame=current;initial_wire=wire(current);}pc::detail::frame(std::cout,current);}
        else std::cout<<"null";
        std::cout<<",\"history_frames\":[";first=true;for(const auto& entry:history->entries()){if(!first)std::cout<<',';first=false;pc::detail::frame(std::cout,replay(entry.model,entry.step,phases[entry.step].name));++replay_frames;}
        std::cout<<"]}";
#else
        std::cout<<"null,\"history_frames\":[]}";
#endif
    };
    for(int step=0;step<static_cast<int>(phases.size());++step){const auto& phase=phases[step];
        if(phase.mutate){a::Operation op(phase.mutate);Model next=*owner;
            if(std::string_view(phase.name)=="updated")next.increment("item-"+std::to_string(size-1));else next.structural(structure_event(phase.name,long_text));
            next.validate();*owner=std::move(next);
        }
#ifndef GUI_MODEL_MEMORY_OBSERVED
        if(phase.mutate){if(std::string_view(phase.name)=="updated")require(reference->handle("dynamic.increment.item-"+std::to_string(size-1)).send(),"Reference callback rejected");else reference->structural(structure_event(phase.name,long_text));}
#endif
        if(limit&&phase.capture){{a::Operation op(phase.capture);history->capture(step,*owner);}if(history->needs_eviction()){require(phase.evict!=nullptr,"Missing memory eviction phase");a::Operation op(phase.evict);history->evict();}}
        {a::Operation op(phase.observe);require(owner->size()<=2047&&history->size()<=static_cast<std::size_t>(limit),"Memory shape/history limit differs");}
        emit(step,false);
    }
#ifndef GUI_MODEL_MEMORY_OBSERVED
    auto expired=reference->handle("dynamic.increment.item-0");const auto native_frames=reference->view.frames(),style_revision=reference->style().revision(),style_attempts=reference->style().attempts(),style_successes=reference->style().successes();
#endif
    {a::Operation op("owner_release");owner.reset();}
#ifndef GUI_MODEL_MEMORY_OBSERVED
    reference.reset();require(!expired.send(),"Memory control reference handle retained owner");require(wire(initial_frame)==initial_wire,"Retained initial Frame changed");
#endif
    emit(static_cast<int>(phases.size()),true);
    {a::Operation op("history_release");history->release();history.reset();}
    a::finish();std::cout<<"],\"observer\":";
#ifdef GUI_MODEL_MEMORY_OBSERVED
    require(a::faults()==0&&a::live_blocks()==0,"Model memory observer fault/final imbalance");a::emit(std::cout);std::cout<<",\"control\":null";
#else
    std::cout<<"null,\"control\":{\"reference_frames\":"<<reference_frames<<",\"native_frames\":"<<native_frames<<",\"history_frames\":"<<replay_frames
        <<",\"style_revision\":"<<style_revision<<",\"style_attempts\":"<<style_attempts<<",\"style_successes\":"<<style_successes<<",\"expired_handle_rejected\":true,\"initial_frame_preserved\":true}";
#endif
}
int main(int argc,char** argv) try {
    require(argc==9,"usage: model-memory --size 8|32|128 --scenario value|structure --history 0|1|4 --text short-ascii|long-utf8");
    require(std::string_view(argv[1])=="--size"&&std::string_view(argv[3])=="--scenario"&&std::string_view(argv[5])=="--history"&&std::string_view(argv[7])=="--text","Memory options differ");
    const std::string n=argv[2],scenario=argv[4],hlimit=argv[6],text=argv[8];
    require(n=="8"||n=="32"||n=="128","Memory size differs");require(scenario=="value"||scenario=="structure","Memory scenario differs");
    require(hlimit=="0"||hlimit=="1"||hlimit=="4","Memory history differs");require(text=="short-ascii"||text=="long-utf8","Memory text profile differs");
    std::cout<<"{\"schema_version\":1,\"case_id\":\"p2-model-memory-gate-v1\",\"protocol_sha256\":\""<<GUI_MODEL_MEMORY_SHA<<"\",\"case\":{\"size\":"<<n<<",\"scenario\":\""<<scenario<<"\",\"history_limit\":"<<hlimit<<",\"text_profile\":\""<<text<<"\",\"policy\":\""<<policy<<"\"},\"mode\":\""
#ifdef GUI_MODEL_MEMORY_OBSERVED
        <<"observed\",\"observer_linked\":true,"
#else
        <<"control\",\"observer_linked\":false,"
#endif
        <<"\"process_memory_bytes\":null,\"timing_ms\":null,";
    if(scenario=="value")run(std::stoi(n),text=="long-utf8",std::stoi(hlimit),value_phases);else run(std::stoi(n),text=="long-utf8",std::stoi(hlimit),structure_phases);
    std::cout<<"}\n";
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
