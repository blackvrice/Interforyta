#include "row_staging.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <tuple>
namespace rs=graphics_ui::hybrid::row_study;
namespace pc=graphics_ui::prototype_contract;
#ifdef GUI_ROW_STAGING_SHARED
using Model=rs::SharedModel;
constexpr auto policy="shared-rows";
#else
using Model=rs::WholeModel;
constexpr auto policy="whole-model";
#endif
using List=rs::List<Model>;
void require(bool value,const char* message) { if(!value) throw std::runtime_error(message); }
std::string encode(const pc::Frame& frame) { std::ostringstream out; pc::detail::frame(out,frame); return out.str(); }
dynamic_input::Event event(std::string op,std::string key={},std::string title={},int value=0,int index=0) { return {"structure",std::move(op),std::move(key),std::move(title),{},value,index}; }
auto model(const List& list) { std::vector<std::tuple<std::string,std::string,int>> result; for(const auto& c:list.cards()) result.emplace_back(c.id,c.title,c.value); return result; }
void reset() {
#ifdef GUI_ROW_STAGING_COUNTS
    rs::counts={};
#endif
}
void write_counts() {
#ifdef GUI_ROW_STAGING_COUNTS
    const auto& c=rs::counts;
    std::cout<<"{\"model_copies\":"<<c.model_copies<<",\"root_refs_copied\":"<<c.root_refs_copied<<",\"table_copies\":"<<c.table_copies
        <<",\"pointer_slots_copied\":"<<c.pointer_slots_copied<<",\"row_copies\":"<<c.row_copies<<",\"row_fields_copied\":"<<c.row_fields_copied
        <<",\"row_creations\":"<<c.row_creations<<",\"structural_table_builds\":"<<c.structural_table_builds<<",\"retained_pointer_copies\":"<<c.retained_pointer_copies<<'}';
#else
    std::cout<<"null";
#endif
}
template<class F> void rejects(List& list,F operation,bool partial=false) {
    const auto before=model(list); const auto frame=encode(list.view.record_prepared()); bool caught=false;
    try { operation(); } catch(const std::exception& error) { if(partial) require(std::string_view(error.what())=="Probe structural rejection","Unexpected partial structure error"); caught=true; }
    require(caught && model(list)==before && encode(list.view.record_prepared())==frame,"Rejected structure changed published model/frame");
}
#ifdef GUI_ROW_STAGING_SHARED
using Root=std::shared_ptr<const rs::SharedModel::Table>;
auto signature(const Root& root) { std::vector<std::tuple<std::string,std::string,int>> result; for(const auto& row:*root) result.emplace_back(row->card.id,row->card.title,row->card.value); return result; }
auto row(const Root& root,const std::string& key) {
    auto found=std::find_if(root->begin(),root->end(),[&](const auto& r){return r->card.id==key;});
    return found==root->end() ? std::shared_ptr<const rs::Row>{}:*found;
}
void verify_identity(const Root& before,const Root& after,int phase) {
    const bool committed=phase==1||phase==2||phase==3||phase==4||phase==6||phase==12||phase==13||phase==15||phase==17||phase==18||phase==19;
    require((before!=after)==committed,"Shared structural root publish/rollback differs");
    const std::string edited=phase==3||phase==12 ? "added":phase==17 ? "item-0":"";
    for(const auto& current:*after) if(const auto old=row(before,current->card.id))
        require((old!=current)==(current->card.id==edited),"Shared structure copied a retained row or reused edited row");
}
#endif
int main(int argc,char** argv) try {
    require(argc==3 && std::string_view(argv[1])=="--size","usage: row-structure --size 8|32|128");
    const std::string arg=argv[2]; require(arg=="8"||arg=="32"||arg=="128","Unregistered structure size"); const int size=std::stoi(arg);
    std::vector<dynamic_input::Card> input; for(int i=0;i<size;++i) input.push_back({"item-"+std::to_string(i),"Item "+std::to_string(i),i});
    reset(); auto list=std::make_unique<List>(std::move(input)); auto removed=list->handle("absent"),cleared=list->handle("absent");
    std::cout<<"{\"schema_version\":1,\"case_id\":\"p2-hybrid-row-structure-v1\",\"protocol_sha256\":\""<<GUI_ROW_STRUCTURE_SHA<<"\",\"policy\":\""<<policy<<"\",\"probe\":\"";
#ifdef GUI_ROW_STAGING_COUNTS
    std::cout<<"counts";
#else
    std::cout<<"control";
#endif
    std::cout<<"\",\"size\":"<<size<<",\"input_policy\":\"preflight-type\",\"timings\":null,\"allocation_bytes\":null,\"steps\":[";
    const std::vector<std::string> phases{"initial","insert_added","reverse","increment_added","erase_added","removed_handle_rejected","reinsert_added","remounted_handle_rejected",
        "duplicate_rejected","missing_erase_rejected","bad_index_rejected","partial_insert_rejected","increment_reinserted_added","clear","cleared_handle_rejected",
        "reinsert_item0","old_key_handle_rejected","increment_item0","reverse_single","clear_again","idle_empty"};
    pc::Frame retained;
#ifdef GUI_ROW_STAGING_SHARED
    std::vector<std::pair<Root,decltype(signature(list->view.model().root_snapshot()))>> history;
    std::shared_ptr<const rs::Row> removed_row,cleared_row;
#endif
    for(int index=0;index<static_cast<int>(phases.size());++index) {
        if(index) reset();
#ifdef GUI_ROW_STAGING_SHARED
        const auto before=list->view.model().root_snapshot();
#endif
        if(index==1) list->structural(event("insert","added","Added",24,1));
        else if(index==2||index==18) list->structural(event("reverse"));
        else if(index==3||index==12||index==17) require(list->handle("dynamic.increment."+std::string(index==17 ? "item-0":"added")).send(),"Fresh structural event failed");
        else if(index==4) list->structural(event("erase","added"));
        else if(index==5||index==7) require(!removed.send(),"Removed/remounted row accepted old event");
        else if(index==6) list->structural(event("insert","added","Added restored",7,0));
        else if(index==8) rejects(*list,[&]{list->structural(event("insert","added","Duplicate",1,0));});
        else if(index==9) rejects(*list,[&]{list->structural(event("erase","absent"));});
        else if(index==10) rejects(*list,[&]{list->structural(event("insert","bad-index","Bad",1,99999));});
        else if(index==11) rejects(*list,[&]{list->partial_structure(event("insert","temporary","Temporary",4,0));},true);
        else if(index==13||index==19) list->structural(event("clear"));
        else if(index==14||index==16) require(!cleared.send(),"Clear/reinsert revived an old row event");
        else if(index==15) list->structural(event("insert","item-0","Item new",2,0));
        const auto frame=list->frame(index,phases[index]); if(!index) retained=frame;
        if(index==3) removed=list->handle("dynamic.increment.added");
        if(index==12) cleared=list->handle("dynamic.increment.item-0");
#ifdef GUI_ROW_STAGING_SHARED
        const auto root=list->view.model().root_snapshot(); verify_identity(before,root,index);
        if(index==3) removed_row=row(root,"added");
        if(index==12) cleared_row=row(root,"item-0");
        if(index==6) require(row(root,"added")!=removed_row,"Reinserted row reused removed object");
        if(index==15) require(row(root,"item-0")!=cleared_row,"Reinsert after clear reused old object");
        history.emplace_back(root,signature(root));
#endif
        if(index) std::cout<<',';
        std::cout<<"{\"phase\":"; pc::detail::string(std::cout,phases[index]); std::cout<<",\"counters\":"; write_counts();
        std::cout<<",\"cards\":"; const auto cards=list->cards();
        pc::detail::array(std::cout,cards,[&](const auto& c){std::cout<<"{\"id\":";pc::detail::string(std::cout,c.id);std::cout<<",\"title\":";pc::detail::string(std::cout,c.title);std::cout<<",\"value\":"<<c.value<<'}';});
        std::cout<<",\"frame\":"; pc::detail::frame(std::cout,frame); std::cout<<'}';
    }
    std::cout<<"],\"execution\":{\"native_frames\":"<<list->view.frames()<<",\"registered_typed_inputs\":"<<list->view.typed_input_count()
        <<",\"style_revision\":"<<list->style().revision()<<",\"style_load_attempts\":"<<list->style().attempts()<<",\"style_load_successes\":"<<list->style().successes()<<'}';
    const auto wire=encode(retained);
    auto terminal=std::make_unique<List>(std::vector<dynamic_input::Card>{{"owner","Owner",1}});
    terminal->frame(0,"teardown-probe"); auto expired=terminal->handle("dynamic.increment.owner");
    reset(); terminal.reset(); list.reset(); require(!expired.send()&&encode(retained)==wire,"Structural owner/frame lifetime failed");
#ifdef GUI_ROW_STAGING_SHARED
    for(const auto& [root,original]:history) require(signature(root)==original,"Structural history root mutated after later edits/teardown");
    std::cout<<",\"shared_identity_verified\":true,\"history_roots_verified\":"<<history.size();
#else
    std::cout<<",\"shared_identity_verified\":null,\"history_roots_verified\":null";
#endif
    std::cout<<",\"teardown_counters\":"; write_counts(); std::cout<<",\"teardown_probe_frames\":1,\"teardown_rejected\":true,\"retained_frame_preserved\":true,\"rollback_checks\":4,\"stale_rejections\":4}\n";
} catch(const std::exception& error) { std::cerr<<error.what()<<'\n'; return 1; }
