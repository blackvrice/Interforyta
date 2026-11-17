#include "row_staging.hpp"
#include <iostream>
#include <sstream>
#include <tuple>
namespace rs=graphics_ui::hybrid::row_study;
namespace pc=graphics_ui::prototype_contract;
#ifdef GUI_ROW_STAGING_SHARED
using Model=rs::SharedModel; constexpr bool shared=true;
#else
using Model=rs::WholeModel; constexpr bool shared=false;
#endif
using List=rs::List<Model>;
static_assert(std::is_nothrow_move_assignable_v<Model>);
void check(bool value,const char* message) { if(!value) throw std::runtime_error(message); }
dynamic_input::Event event(std::string op,std::string key={},std::string title={},int value=0,int index=0) { return {"unit",std::move(op),std::move(key),std::move(title),{},value,index}; }
std::string encode(const pc::Frame& frame) { std::ostringstream out; pc::detail::frame(out,frame); return out.str(); }
auto model(const auto& list) { std::vector<std::tuple<std::string,std::string,int>> result; for(const auto& c:list.cards()) result.emplace_back(c.id,c.title,c.value); return result; }
template<class L,class F> void rejects(L& list,F operation) {
    const auto before=model(list); const auto frame=encode(list.view.record_prepared()); bool caught=false;
    try { operation(); } catch(const std::exception&) { caught=true; }
    check(caught&&model(list)==before&&encode(list.view.record_prepared())==frame,"Rejected structure changed model/prepared frame");
}
void counts(std::uint64_t old_size,std::uint64_t created,std::uint64_t built,std::uint64_t retained) {
    const auto& c=rs::counts;
    check(c.model_copies==1&&c.root_refs_copied==std::uint64_t(shared)&&c.row_copies==(shared?0:old_size)&&c.row_fields_copied==c.row_copies*3
        &&c.row_creations==created&&c.structural_table_builds==(shared?built:0)&&c.retained_pointer_copies==(shared?retained:0)
        &&c.table_copies==0&&c.pointer_slots_copied==0,"Structural copy/create/build accounting differs");
}
int main() try {
    List list({{"a","Alpha",1},{"b","Beta",2},{"c","Gamma",3}}); const auto initial=list.frame(0,"initial"); const auto wire=encode(initial);
    rs::counts={}; list.structural(event("insert","x","New",4,1)); counts(3,1,1,3); list.frame(1,"insert");
    auto removed=list.handle("dynamic.increment.x");
    rs::counts={}; list.structural(event("reverse")); counts(4,0,1,4); list.frame(2,"reverse");
    check(!removed.send(),"Reverse accepted an old snapshot handle"); removed=list.handle("dynamic.increment.x");
    rs::counts={}; list.structural(event("erase","x")); counts(4,0,1,3);
    list.structural(event("insert","x","Again",7,0));
    check(!removed.send(),"Renderless erase/reinsert revived removed event"); list.frame(3,"reinsert");
    auto current=list.handle("dynamic.increment.x");
    for(const auto& bad:{event("insert","x","Duplicate",1,0),event("erase","absent"),event("insert","new","Bad",1,-1),event("insert","new","Bad",1,99999),
        event("insert","new",std::string(1,static_cast<char>(0xff)),1,0),event("insert","new","Bad",-1,0),event("unknown")}) {
        rs::counts={}; rejects(list,[&]{list.structural(bad);}); counts(4,0,0,0);
    }
    for(const auto& op:{event("insert","temporary","Temporary",1,0),event("erase","x"),event("reverse"),event("clear")}) rejects(list,[&]{list.partial_structure(op);});
    check(current.send()&&list.cards()[0].value==8,"Rejected structure invalidated current event/value"); list.frame(4,"increment");
    auto cleared=list.handle("dynamic.increment.x"); rs::counts={}; list.structural(event("clear")); counts(4,0,1,0); list.frame(5,"empty");
    check(list.cards().empty()&&list.view.record_prepared().nodes.size()==2&&!cleared.send(),"Clear retained rows or old event");
    list.structural(event("insert","x","Fresh",2,0)); check(!cleared.send(),"Clear/reinsert revived old event"); list.frame(6,"fresh");
    auto movable=list.handle("dynamic.increment.x"); auto moved=std::move(list); check(movable.send(),"Moving structural owner lost current event"); moved.frame(7,"moved");
    auto expired=moved.handle("dynamic.increment.x"); {auto terminal=std::move(moved);}
    rs::counts={}; check(!expired.send(std::string("bad"))&&rs::counts.model_copies==0&&encode(initial)==wire,"Expired structural event or retained frame failed");
    List empty({}); empty.frame(0,"empty"); empty.structural(event("reverse")); empty.structural(event("clear")); empty.frame(1,"still-empty");
    rejects(empty,[&]{empty.structural(event("erase","absent"));});
    std::vector<dynamic_input::Card> maximum; for(int i=0;i<2047;++i) maximum.push_back({std::to_string(i),"Item",i});
    Model full(std::move(maximum)); bool limited=false; try {full.structural(event("insert","overflow","Overflow",1,0));} catch(const std::invalid_argument&){limited=true;}
    check(limited&&full.size()==2047,"Structural insertion exceeded node budget");
    using SharedList=rs::List<rs::SharedModel>;
    SharedList roots({{"a","Alpha",1},{"b","Beta",2},{"c","Gamma",3}}); roots.frame(0,"root");
    auto old=roots.view.model().root_snapshot(); const auto a=old->at(0),b=old->at(1),c=old->at(2);
    roots.structural(event("insert","x","New",9,1)); auto inserted=roots.view.model().root_snapshot(); auto x=inserted->at(1);
    check(inserted!=old&&inserted->at(0)==a&&inserted->at(2)==b&&inserted->at(3)==c,"Insert did not share original rows");
    roots.structural(event("reverse")); auto reversed=roots.view.model().root_snapshot();
    check(reversed->at(0)==c&&reversed->at(1)==b&&reversed->at(2)==x&&reversed->at(3)==a&&old->at(0)==a,"Reverse changed old order or retained identity");
    roots.frame(1,"reversed");
    const auto before=roots.view.model().root_snapshot(); rejects(roots,[&]{roots.partial_structure(event("clear"));}); check(roots.view.model().root_snapshot()==before,"Rejected clear published a new root");
    std::weak_ptr<const rs::Row> abandoned;
    rejects(roots,[&]{roots.view.mutate([&](auto& staged){staged.structural(event("insert","temporary","Temp",1,0));abandoned=staged.root_snapshot()->at(0);throw std::runtime_error("abort");});});
    check(abandoned.expired()&&roots.view.model().root_snapshot()==before,"Failed insert retained unpublished row/root");
    roots.structural(event("erase","x")); roots.structural(event("insert","x","Remounted",2,0)); auto remounted=roots.view.model().root_snapshot();
    check(remounted->at(0)!=x&&x->card.value==9&&old->size()==3&&inserted->size()==4,"Erase/reinsert reused old row or mutated history");
    roots.structural(event("clear")); roots.structural(event("insert","x","After clear",3,0));
    check(roots.view.model().root_snapshot()->at(0)!=remounted->at(0)&&remounted->at(0)->card.value==2,"Clear/reinsert mutated old root");
    // An erased row lives exactly as long as an explicitly retained root keeps it.
    std::weak_ptr<const rs::Row> lifetime;
    {SharedList owner({{"only","Only",1}}); owner.frame(0,"only"); auto saved=owner.view.model().root_snapshot(); lifetime=saved->at(0);
     owner.structural(event("erase","only")); check(!lifetime.expired(),"Old root did not retain erased row"); saved.reset(); check(lifetime.expired(),"Erased row retained without an owning root");}
    std::cout<<"Structural insert/erase/reverse/clear, renderless remount, fresh identity/history roots, failed-row release, rollback/limits and owner lifetime passed\n";
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
