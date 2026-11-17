#include "row_history.hpp"
#include <iostream>
#include <sstream>
namespace h=graphics_ui::hybrid;
namespace rs=h::row_study;
namespace pc=graphics_ui::prototype_contract;
#ifdef GUI_ROW_STAGING_SHARED
using Model=rs::SharedModel;
#else
using Model=rs::WholeModel;
#endif
using List=rs::List<Model>;
void check(bool value,const char* message) { if(!value) throw std::runtime_error(message); }
template<class F> void rejects(F operation) { bool caught=false;try{operation();}catch(const std::exception&){caught=true;}check(caught,"History operation was not rejected"); }
std::string encode(const pc::Frame& frame) {std::ostringstream out;pc::detail::frame(out,frame);return out.str();}
dynamic_input::Event event(std::string op,std::string key={},std::string title={},int value=0) {return {"history",std::move(op),std::move(key),std::move(title),{},value,0};}
struct ThrowingModel {
    static inline bool fail=false;
    int value;
    explicit ThrowingModel(int v):value(v){}
    ThrowingModel(const ThrowingModel& other):value(other.value){if(fail)throw std::runtime_error("copy failed");}
    ThrowingModel(ThrowingModel&&) noexcept=default;
    ThrowingModel& operator=(ThrowingModel&&) noexcept=default;
};
int main() try {
    rs::History<Model> zero(0); Model input({{"a","Alpha",1}});
    check(!zero.capacity(),"Disabled history allocated slots");rejects([&]{zero.capture(0,input);});rejects([&]{zero.evict();});
    rs::History<Model> history(4);std::vector<pc::Frame> saved;
    {
        List owner({{"a","Alpha",1},{"b","Beta",2}});
        saved.push_back(owner.frame(0,"initial"));history.capture(0,owner.view.model());
        check(owner.handle("dynamic.increment.a").send(),"Current callback rejected");
        saved.push_back(owner.frame(1,"updated"));history.capture(1,owner.view.model());
        owner.structural(event("erase","a"));saved.push_back(owner.frame(2,"erased"));history.capture(2,owner.view.model());
        owner.structural(event("insert","a","Fresh",7));saved.push_back(owner.frame(3,"reinserted"));history.capture(3,owner.view.model());
        owner.structural(event("clear"));history.capture(4,owner.view.model());
        check(history.size()==5&&history.needs_eviction(),"Transient extra history slot missing");
        rejects([&]{history.capture(5,owner.view.model());});history.evict();
        check(history.size()==4&&history.entries().front().step==1,"FIFO eviction retained wrong version");
    }
    const std::vector<std::string> phases={"initial","updated","erased","reinserted","cleared"};
    for(const auto& entry:history.entries()) {
        auto style=std::make_shared<h::Styles>(GUI_HYBRID_DYNAMIC_STYLE,h::validate_dynamic_style);
        h::View<Model> replay(entry.model,std::move(style),rs::description<Model>);
        auto frame=replay.frame(entry.step,phases.at(entry.step));
        if(entry.step<4)check(encode(frame)==encode(saved.at(entry.step)),"History changed after owner destruction");
        else check(frame.nodes.size()==2,"Clear history retained rows");
    }
    check(saved.front().nodes.at(2).text=="Alpha: 1","Saved Frame changed during history updates");
    history.release();check(!history.size()&&!history.capacity(),"History release retained models/capacity");
    rs::History<rs::SharedModel> retained(1);std::weak_ptr<const rs::Row> old_row;std::weak_ptr<const rs::SharedModel::Table> old_root;
    {
        rs::List<rs::SharedModel> owner({{"only","Only",1}});owner.frame(0,"initial");
        retained.capture(0,owner.view.model());old_root=owner.view.model().root_snapshot();old_row=owner.view.model().root_snapshot()->at(0);
        owner.structural(event("clear"));check(!old_row.expired(),"History failed to retain erased row");
        retained.capture(1,owner.view.model());retained.evict();
        check(old_row.expired()&&old_root.expired(),"Eviction retained an unowned old row/root");
        old_root=owner.view.model().root_snapshot();
    }
    check(!old_root.expired(),"Owner destruction discarded retained root");retained.release();check(old_root.expired(),"Final release retained root");
    rs::History<ThrowingModel> failure(1);ThrowingModel source(3);failure.capture(0,source);ThrowingModel::fail=true;
    rejects([&]{failure.capture(1,source);});check(failure.size()==1&&failure.entries().front().model.value==3&&!failure.needs_eviction(),"Failed capture changed published history");
    std::cout<<"Bounded FIFO, immutable replay/Frame, owner destruction, eviction/final row-root release and failed capture passed\n";
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
