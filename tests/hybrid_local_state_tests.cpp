#include "local_state.hpp"
#include <iostream>
#include <sstream>
#include <tuple>
namespace h = graphics_ui::hybrid;
namespace pc = graphics_ui::prototype_contract;
void check(bool value,const char* message) { if (!value) throw std::runtime_error(message); }
std::string encode(const pc::Frame& frame) { std::ostringstream out; pc::detail::frame(out,frame); return out.str(); }
const pc::Node& node(const pc::Frame& frame,const std::string& id) {
    auto found=std::find_if(frame.nodes.begin(),frame.nodes.end(),[&](const auto& item) { return item.id == id; });
    if (found == frame.nodes.end()) throw std::runtime_error("Missing Hybrid local node"); return *found;
}
auto snapshot(const h::LocalComponents& list) { return std::tuple{list.props(),list.cells(),list.stats(),encode(list.view.record_prepared())}; }
template<class F> void rejects(h::LocalComponents& list,F operation) {
    const auto before=snapshot(list); bool caught=false;
    try { operation(); } catch (const std::exception&) { caught=true; }
    check(caught && snapshot(list) == before,"Rejected Hybrid local update changed props/state/generation/frame");
}
std::string replace(std::string source,const std::string& before,const std::string& after) {
    auto at=source.find(before); check(at != std::string::npos,"Missing local style test anchor"); source.replace(at,before.size(),after); return source;
}
int main() try {
    h::LocalComponents list; const auto initial=list.frame(0,"initial"); const auto initial_bytes=encode(initial);
    check(list.handle("left","alpha").send(),"Local left click failed"); list.frame(1,"increment");
    const auto cells=list.cells(); const auto props=list.props(); const auto stats=list.stats();
    bool missing=false;
    try { list.style().reload_file(GUI_HYBRID_DEFAULT_STYLE); } catch (const h::StyleError& error) { missing=error.code == "E_STYLE_LAYOUT" && error.message.starts_with("missing local layout."); }
    check(missing && list.style().revision() == 1 && list.cells() == cells && list.props() == props && list.stats() == stats,"Missing local style changed state");
    std::ifstream input(GUI_HYBRID_LOCAL_STYLE,std::ios::binary); const std::string source((std::istreambuf_iterator<char>(input)),{});
    auto current=list.handle("right","alpha");
    bool range=false,shape=false;
    try { list.style().reload(replace(source,"local_row_pitch: 100;","local_row_pitch: 0;"),"range.gstyle"); } catch (const h::StyleError& error) { range=error.code == "E_STYLE_RANGE"; }
    try { list.style().reload(replace(source,"local_right_x: 744;","local_right_x: 1048576;"),"shape.gstyle"); } catch (const h::StyleError& error) { shape=error.code == "E_STYLE_LAYOUT"; }
    check(range && shape && list.style().revision() == 1 && current.send(),"Bad local style invalidated current event"); list.frame(2,"right");
    auto old=list.handle("left","alpha"); const auto before_style=list.cells();
    auto changed=replace(source,"local_right_x: 744;","local_right_x: 768;"); changed=replace(changed,"local_counter_width: 400;","local_counter_width: 420;");
    list.style().reload(changed,"changed.gstyle"); check(!old.send(),"Local style change accepted stale event");
    bool refresh=false; try { (void)list.view.record_prepared(); } catch (const std::logic_error&) { refresh=true; }
    auto frame=list.frame(3,"style");
    check(refresh && list.cells() == before_style && list.props() == props && node(frame,"local.right.counter.alpha").bounds.x == 768
        && node(frame,"local.left.counter.alpha").bounds.width == 420,"Local geometry reload changed/reset cells");
    const auto version=list.style().revision(); auto same=list.handle("left","alpha");
    list.style().reload(changed+"\n// same declarations\n","same.gstyle"); check(list.style().revision() == version && same.send(),"Same local style invalidated current handle"); list.frame(4,"same");
    const auto after_click=list.cells(); list.style().reload(source,"restored.gstyle"); frame=list.frame(5,"restored");
    check(list.cells() == after_click && node(frame,"local.right.counter.alpha").bounds.x == 744 && node(frame,"local.left.counter.alpha").bounds.width == 400
        && encode(initial) == initial_bytes && node(initial,"local.left.counter.alpha").value == pc::Value{std::int64_t(0)},"Restore/retained frame lost local state");
    rejects(list,[&] { list.view.mutate([](auto& model) { model.instances[1].generation=model.instances[0].generation; }); });
    rejects(list,[&] { list.view.mutate([](auto& model) { model.instances[0].count=-1; }); });
    rejects(list,[&] { list.view.mutate([](auto& model) { ++model.released; }); });
    rejects(list,[&] { list.view.mutate([](auto& model) { model.instances.pop_back(); }); });
    auto fresh=list.handle("left","alpha"); check(fresh.send(),"Rejected local metadata edit consumed revision"); list.frame(6,"fresh");
    list.view.mutate([](auto& model) { model.cell("left","alpha").count=std::numeric_limits<std::int64_t>::max(); }); list.frame(7,"maximum");
    rejects(list,[&] { (void)list.handle("left","alpha").send(); });
    list.view.mutate([](auto& model) { model.created=std::numeric_limits<std::int64_t>::max(); model.released=model.created-static_cast<std::int64_t>(model.instances.size()); }); list.frame(8,"generation-max");
    rejects(list,[&] { list.reset("right","alpha"); });
    std::vector<local_input::Prop> excessive; for (int index=0;index<65;++index) excessive.push_back({"item"+std::to_string(index),"Item"});
    bool limited=false; try { h::LocalComponents bad(std::move(excessive)); } catch (const std::invalid_argument&) { limited=true; }
    check(limited,"Hybrid local prop bound not enforced");
    bool invalid_utf8=false; try { h::LocalComponents bad({{"alpha",std::string(1,static_cast<char>(0xff))}}); } catch (const std::invalid_argument&) { invalid_utf8=true; }
    check(invalid_utf8,"Hybrid local title UTF-8 validation missing");
    std::cout << "Hybrid local external geometry/reload preservation, cell/accounting validation, overflow and bounded props contracts passed\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
