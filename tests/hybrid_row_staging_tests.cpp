#include "row_staging.hpp"
#include <iostream>
#include <sstream>
#include <tuple>
namespace h = graphics_ui::hybrid;
namespace rs = h::row_study;
namespace pc = graphics_ui::prototype_contract;
#ifdef GUI_ROW_STAGING_SHARED
using Model = rs::SharedModel;
constexpr bool shared = true;
#else
using Model = rs::WholeModel;
constexpr bool shared = false;
#endif
using List = rs::List<Model>;
static_assert(std::is_nothrow_move_assignable_v<Model>);
void check(bool value,const char* message) { if (!value) throw std::runtime_error(message); }
std::string encode(const pc::Frame& frame) { std::ostringstream out; pc::detail::frame(out,frame); return out.str(); }
auto model(const List& list) { std::vector<std::tuple<std::string,std::string,int>> rows; for (const auto& c:list.cards()) rows.emplace_back(c.id,c.title,c.value); return rows; }
template<class F> void rejects(List& list,F operation) {
    const auto before=model(list); const auto frame=encode(list.view.record_prepared()); bool caught=false;
    try { operation(); } catch (const std::exception&) { caught=true; }
    check(caught && model(list)==before && encode(list.view.record_prepared())==frame,"Stage failure changed published row model/frame");
}
void stage_counts(std::uint64_t rows,std::uint64_t tables=0,std::uint64_t slots=0) {
    check(rs::counts.model_copies==1 && rs::counts.root_refs_copied==std::uint64_t(shared) && rs::counts.row_copies==rows
        && rs::counts.row_fields_copied==rows*3 && rs::counts.table_copies==tables && rs::counts.pointer_slots_copied==slots,"Actual staged constructor/table counts differ");
}
int main() try {
    List list({{"a","Alpha",1},{"b","Beta",2},{"c","한글",3}});
    const auto initial=list.frame(0,"initial"); const auto initial_wire=encode(initial);
    rs::counts={}; rejects(list,[&] { (void)list.handle("dynamic.increment.c").send(std::string("bad")); }); check(rs::counts.model_copies==0 && rs::counts.row_copies==0,"Bad type staged a row model");
    rs::counts={}; rejects(list,[&] { list.invalid_increment(); }); stage_counts(shared ? 0:3);
    rs::counts={}; rejects(list,[&] { list.partial_write(); }); stage_counts(shared ? 1:3,shared ? 1:0,shared ? 3:0);
    auto current=list.handle("dynamic.increment.c"); rs::counts={};
    rejects(list,[&] { list.view.mutate([](auto& staged) { staged.invalid_title("c"); }); }); stage_counts(shared ? 1:3,shared ? 1:0,shared ? 3:0);
    rs::counts={}; check(current.send(),"Failed stage invalidated current row handle"); stage_counts(shared ? 1:3,shared ? 1:0,shared ? 3:0);
    check(list.cards().back().value==4 && encode(initial)==initial_wire,"Valid row update corrupted retained frame");
    rs::counts={}; check(!current.send(),"Stale revision row event accepted"); check(rs::counts.model_copies==0,"Stale event staged rows");
    list.frame(1,"updated"); auto moved_handle=list.handle("dynamic.increment.a"); auto moved=std::move(list);
    check(moved_handle.send(),"Moving row owner invalidated current handle"); bool moved_rejected=false;
    try { (void)list.cards(); } catch (const std::logic_error&) { moved_rejected=true; } check(moved_rejected,"Moved-from row list accessible");
    moved.frame(2,"moved"); auto expired=moved.handle("dynamic.increment.a");
    { auto temporary=std::move(moved); }
    rs::counts={}; check(!expired.send(std::string("bad")) && rs::counts.model_copies==0,"Destroyed owner retained event/staged model");
    List overflow({{"maximum","Maximum",std::numeric_limits<int>::max()}}); overflow.frame(0,"overflow");
    rs::counts={}; rejects(overflow,[&] { (void)overflow.handle("dynamic.increment.maximum").send(); }); stage_counts(1,shared ? 1:0,shared ? 1:0);
    List empty({}); check(empty.frame(0,"empty").nodes.size()==2,"Empty row model failed");
    for (const auto& input : {std::vector<dynamic_input::Card>{{"x","X",1},{"x","Duplicate",2}},std::vector<dynamic_input::Card>{{"bad",std::string(1,static_cast<char>(0xff)),1}},std::vector<dynamic_input::Card>{{"negative","Negative",-1}}}) {
        bool caught=false; try { List invalid(input); } catch (const std::invalid_argument&) { caught=true; } check(caught,"Invalid initial row model accepted");
    }
    std::vector<dynamic_input::Card> too_many; for(int i=0;i<2048;++i) too_many.push_back({std::to_string(i),"Item",0});
    bool limited=false; try { List invalid(std::move(too_many)); } catch (const std::invalid_argument&) { limited=true; } check(limited,"Row limit not enforced");
    // Persistent roots expose only const rows; a failed or successful stage cannot mutate an older root.
    rs::SharedModel original({{"a","Alpha",1},{"b","Beta",2},{"c","Gamma",3}}); const auto old=original.root_snapshot();
    static_assert(std::is_const_v<rs::SharedModel::Table::value_type::element_type>);
    auto staged=original; staged.increment("b"); const auto next=staged.root_snapshot();
    check(old!=next && old->at(0)==next->at(0) && old->at(2)==next->at(2) && old->at(1)!=next->at(1),"Shared stage copied untouched rows or reused changed row");
    check(old->at(1)->card.value==2 && next->at(1)->card.value==3 && original.card(1).value==2,"Shared stage mutated older root");
    auto twice=staged; twice.increment("a"); check(next->at(0)->card.value==1 && twice.card(0).value==2 && old->at(0)==next->at(0),"Successive root update lost isolation");
    List styled({{"a","Alpha",1}}); const auto style_frame=encode(styled.frame(0,"style")); auto style_handle=styled.handle("dynamic.increment.a");
    bool invalid_style=false; try { styled.style().reload("invalid style","bad.gstyle"); } catch(const h::StyleError&) { invalid_style=true; }
    check(invalid_style && encode(styled.view.record_prepared())==style_frame && style_handle.send(),"Rejected style changed row state/event");
    styled.frame(1,"after-bad-style"); auto old_style=styled.handle("dynamic.increment.a");
    std::ifstream input(GUI_HYBRID_DYNAMIC_STYLE,std::ios::binary); std::string changed((std::istreambuf_iterator<char>(input)),{});
    const auto at=changed.find("dynamic_row_width: 600;"); check(at!=std::string::npos,"Missing row style anchor"); changed.replace(at,23,"dynamic_row_width: 640;");
    styled.style().reload(changed,"changed.gstyle"); rs::counts={}; check(!old_style.send(std::string("bad")) && rs::counts.model_copies==0,"Changed style accepted/staged stale event");
    const auto refreshed=styled.frame(2,"style-refresh"); check(refreshed.nodes[2].bounds.width==640 && styled.cards()[0].value==2,"Style refresh lost row value/geometry");
    auto prepared=std::make_shared<h::Styles>(GUI_HYBRID_DYNAMIC_STYLE,h::validate_dynamic_style); std::weak_ptr<h::Styles> weak_style=prepared;
    { List transferred({{"a","Alpha",1}},std::move(prepared)); check(!prepared&&!weak_style.expired(),"Prepared row style ownership was not transferred"); transferred.frame(0,"prepared-style"); }
    check(weak_style.expired(),"Prepared style survived its last list owner");
    bool null_style=false; try { List invalid({{"a","Alpha",1}},std::shared_ptr<h::Styles>{}); } catch(const std::invalid_argument&) { null_style=true; }
    check(null_style,"Null prepared row style accepted");
    std::cout << "Row staging rollback/overflow/UTF-8/limits, actual constructor counts, immutable root sharing, retained frames, prepared style transfer/release and owner lifetime passed\n";
} catch(const std::exception& error) { std::cerr<<error.what()<<'\n'; return 1; }
