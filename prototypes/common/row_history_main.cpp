#include "row_history.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#if defined(GUI_ROW_STAGING_COUNTS) || defined(GUI_MODEL_COPY_COUNTS) || defined(GUI_DSL_SCOPE_COUNTS)
#error "Cost binaries must not contain copy/scope counters"
#endif
#ifndef GUI_ROW_HISTORY_STUDY
#error "Cost host requires an explicit study target"
#endif
namespace h=graphics_ui::hybrid;
namespace rs=h::row_study;
namespace pc=graphics_ui::prototype_contract;
#ifdef GUI_ROW_STAGING_SHARED
using Model=rs::SharedModel; constexpr auto policy="shared-rows";
#else
using Model=rs::WholeModel; constexpr auto policy="whole-model";
#endif
using List=rs::List<Model>;
using Clock=std::chrono::steady_clock;
void require(bool value,const char* message) { if(!value) throw std::runtime_error(message); }
template<class F> double timed(F operation) { const auto start=Clock::now(); operation(); return std::chrono::duration<double,std::milli>(Clock::now()-start).count(); }
std::string fingerprint(const std::string& wire) { std::uint64_t hash=14695981039346656037ull; for(unsigned char byte:wire){hash^=byte;hash*=1099511628211ull;} std::ostringstream out;out<<std::hex<<std::setfill('0')<<std::setw(16)<<hash;return out.str(); }
std::vector<dynamic_input::Card> cards(int size) { std::vector<dynamic_input::Card> result; for(int i=0;i<size;++i) result.push_back({"item-"+std::to_string(i),"Item "+std::to_string(i),i}); return result; }
dynamic_input::Event event(std::string op,std::string key={},std::string title={},int value=0,int index=0) { return {"cost",std::move(op),std::move(key),std::move(title),{},value,index}; }
int main(int argc,char** argv) try {
    require(argc==7||argc==8,"usage: row-cost --size 8|32|128 --scenario value|structure --history 0|1|4 [--check]");
    require(std::string_view(argv[1])=="--size"&&std::string_view(argv[3])=="--scenario","Missing cost option");
    const std::string arg=argv[2],scenario=argv[4]; require(arg=="8"||arg=="32"||arg=="128","Unregistered cost size");
    require(scenario=="value"||scenario=="structure","Unregistered cost scenario"); require(std::string_view(argv[5])=="--history","Missing history option"); const std::string history_arg=argv[6];
    require(history_arg=="0"||history_arg=="1"||history_arg=="4","Unregistered history limit"); const int limit=std::stoi(history_arg); const bool check=argc==8;
    require(!check||std::string_view(argv[7])=="--check","Unknown cost option"); const int size=std::stoi(arg),warmup=check?1:3,count=check?2:13;
    const std::vector<std::string> phases=scenario=="value"?std::vector<std::string>{"initial","updated","idle"}:std::vector<std::string>{"initial","inserted","reversed","erased","cleared","reinserted","idle"};
    std::vector<std::string> witnesses;
    std::vector<std::vector<std::string>> history_witnesses;
    const auto replay=[&](const auto& history) {
        std::vector<std::string> wires;
        for(const auto& entry:history.entries()) {
            auto style=std::make_shared<h::Styles>(GUI_HYBRID_DYNAMIC_STYLE,h::validate_dynamic_style);
            h::View<Model> view(entry.model,std::move(style),rs::description<Model>);
            auto frame=view.frame(entry.step,phases.at(entry.step)); std::ostringstream out;pc::detail::frame(out,frame);wires.push_back(out.str());
        }
        return wires;
    };
    std::cout<<std::setprecision(17)<<"{\"schema_version\":1,\"case_id\":\"p2-hybrid-row-history-v1\",\"protocol_sha256\":\""<<GUI_ROW_HISTORY_SHA
        <<"\",\"policy\":\""<<policy<<"\",\"size\":"<<size<<",\"scenario\":\""<<scenario<<"\",\"run_kind\":\""<<(check?"check":"pilot")
        <<"\",\"counter_mode\":\"disabled\",\"history_limit\":"<<limit<<",\"input_policy\":\"preflight-type\",\"independent_layout_ms\":null,\"allocation_bytes\":null,\"samples\":[";
    for(int cycle=0;cycle<count;++cycle) {
        std::map<std::string,double> times; std::shared_ptr<h::Styles> prepared_style; std::unique_ptr<List> list; std::unique_ptr<rs::History<Model>> history;
        times["style_ms"]=timed([&]{prepared_style=std::make_shared<h::Styles>(GUI_HYBRID_DYNAMIC_STYLE,h::validate_dynamic_style);});
        times["model_ms"]=timed([&]{list=std::make_unique<List>(cards(size),std::move(prepared_style));history=std::make_unique<rs::History<Model>>(limit);});
        require(!prepared_style,"Cost host retained external style owner");
        std::vector<std::string> hashes; std::vector<std::size_t> bytes,row_counts,history_counts; std::vector<std::vector<int>> history_steps; std::vector<std::vector<std::string>> replay_hashes;
        for(int sequence=0;sequence<static_cast<int>(phases.size());++sequence) {
            const auto& phase=phases[sequence];
            if(phase=="updated") times[phase+"_mutate_ms"]=timed([&]{require(list->handle("dynamic.increment.item-"+std::to_string(size-1)).send(),"Cost callback rejected");});
            else if(phase=="inserted") times[phase+"_mutate_ms"]=timed([&]{list->structural(event("insert","added","Added",24,1));});
            else if(phase=="reversed") times[phase+"_mutate_ms"]=timed([&]{list->structural(event("reverse"));});
            else if(phase=="erased") times[phase+"_mutate_ms"]=timed([&]{list->structural(event("erase","added"));});
            else if(phase=="cleared") times[phase+"_mutate_ms"]=timed([&]{list->structural(event("clear"));});
            else if(phase=="reinserted") times[phase+"_mutate_ms"]=timed([&]{list->structural(event("insert","item-0","Item new",2,0));});
            if(limit && phase!="idle") {
                times[phase+"_capture_ms"]=timed([&]{history->capture(sequence,list->view.model());});
                if(history->needs_eviction()) times[phase+"_evict_ms"]=timed([&]{history->evict();});
            }
            history_counts.push_back(history->size()); std::vector<int> steps;for(const auto& entry:history->entries()) steps.push_back(entry.step);history_steps.push_back(std::move(steps));
            times[phase+"_prepare_ms"]=timed([&]{list->view.prepare(sequence,phase);});
            pc::Frame frame;
            times[phase+"_record_ms"]=timed([&]{frame=list->view.record_prepared();});
            const auto rows=list->view.model().size(); require(frame.nodes.size()==rows*2+2&&frame.paint.size()==rows*4+3,"Cost frame shape differs");
            std::string wire;
            times[phase+"_serialize_ms"]=timed([&]{std::ostringstream out;pc::detail::frame(out,frame);wire=out.str();});
            hashes.push_back(fingerprint(wire)); bytes.push_back(wire.size()); row_counts.push_back(rows);
            if(!cycle) witnesses.push_back(wire);
            times[phase+"_release_ms"]=timed([&]{frame=pc::Frame{};std::string{}.swap(wire);});
            if(check) {auto wires=replay(*history);std::vector<std::string> values;for(const auto& item:wires) values.push_back(fingerprint(item));replay_hashes.push_back(std::move(values));if(!cycle)history_witnesses.push_back(std::move(wires));}
        }
        const auto native_frames=list->view.frames(),style_revision=list->style().revision(),style_attempts=list->style().attempts(),style_successes=list->style().successes();
        const auto final_rows=list->view.model().size(); require(native_frames==phases.size()&&style_revision==1&&style_attempts==1&&style_successes==1,"Cost native/style execution differs");
        auto expired=std::make_optional(list->handle("dynamic.increment.item-0"));
        times["teardown_ms"]=timed([&]{list.reset();}); require(!expired->send(),"Cost handle retained destroyed owner");
        if(check) {auto wires=replay(*history);std::vector<std::string> values;for(const auto& item:wires) values.push_back(fingerprint(item));replay_hashes.push_back(std::move(values));if(!cycle)history_witnesses.push_back(std::move(wires));}
        times["history_release_ms"]=timed([&]{history->release();history.reset();}); require(!history,"History owner survived release");
        times["handle_release_ms"]=timed([&]{expired.reset();});
        if(cycle) std::cout<<',';
        std::cout<<"{\"cycle\":"<<cycle<<",\"warmup\":"<<(cycle<warmup?"true":"false")<<",\"timings\":{"; bool first=true;
        for(const auto& [key,value]:times){if(!first)std::cout<<',';first=false;pc::detail::string(std::cout,key);std::cout<<':'<<value;}
        std::cout<<"},\"frame_fnv1a64\":";pc::detail::array(std::cout,hashes,[&](const auto& value){pc::detail::string(std::cout,value);});
        std::cout<<",\"serialized_bytes\":";pc::detail::array(std::cout,bytes,[&](auto value){std::cout<<value;});
        std::cout<<",\"row_counts\":";pc::detail::array(std::cout,row_counts,[&](auto value){std::cout<<value;});
        std::cout<<",\"history_counts\":";pc::detail::array(std::cout,history_counts,[&](auto value){std::cout<<value;});
        std::cout<<",\"history_step_ids\":";pc::detail::array(std::cout,history_steps,[&](const auto& values){pc::detail::array(std::cout,values,[&](auto value){std::cout<<value;});});
        std::cout<<",\"history_replay_hashes\":";pc::detail::array(std::cout,replay_hashes,[&](const auto& values){pc::detail::array(std::cout,values,[&](const auto& value){pc::detail::string(std::cout,value);});});
        std::cout<<",\"history_released\":true";
        std::cout<<",\"native_frames\":"<<native_frames<<",\"final_rows\":"<<final_rows<<",\"style_revision\":"<<style_revision
            <<",\"style_load_attempts\":"<<style_attempts<<",\"style_load_successes\":"<<style_successes<<",\"teardown_rejected\":true}";
    }
    std::cout<<"],\"witness_frames\":[";for(std::size_t index=0;index<witnesses.size();++index){if(index)std::cout<<',';std::cout<<witnesses[index];}std::cout<<"],\"history_witness_frames\":[";for(std::size_t group=0;group<history_witnesses.size();++group){if(group)std::cout<<',';std::cout<<'[';for(std::size_t i=0;i<history_witnesses[group].size();++i){if(i)std::cout<<',';std::cout<<history_witnesses[group][i];}std::cout<<']';}std::cout<<"]}\n";
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
