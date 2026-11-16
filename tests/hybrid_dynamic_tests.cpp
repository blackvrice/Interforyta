#include "dynamic_list.hpp"
#include <iostream>
#include <sstream>
#include <tuple>
namespace h = graphics_ui::hybrid;
namespace pc = graphics_ui::prototype_contract;
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
const pc::Node& node(const pc::Frame& frame, const std::string& id) {
    auto found = std::find_if(frame.nodes.begin(), frame.nodes.end(), [&](const auto& item) { return item.id == id; });
    if (found == frame.nodes.end()) throw std::runtime_error("Missing Hybrid dynamic node"); return *found;
}
std::string encode(const pc::Frame& frame) { std::ostringstream out; pc::detail::frame(out, frame); return out.str(); }
auto model(const h::DynamicList& list) {
    std::vector<std::tuple<std::string,std::string,int>> result;
    for (const auto& card : list.cards()) result.emplace_back(card.id,card.title,card.value); return result;
}
dynamic_input::Event event(std::string op, std::string key = {}, std::string title = {}, int value = 0, int index = 0) {
    return {"unit",std::move(op),std::move(key),std::move(title),{},value,index};
}
template<class F> void rejects(h::DynamicList& list, F operation) {
    const auto before = model(list); const auto frame = encode(list.view.record_prepared()); bool caught = false;
    try { operation(); } catch (const std::exception&) { caught = true; }
    check(caught && model(list) == before && encode(list.view.record_prepared()) == frame, "Rejected Hybrid dynamic update changed model/frame");
}
std::string replace(std::string source, const std::string& before, const std::string& after) {
    auto at = source.find(before); check(at != std::string::npos,"Missing dynamic style mutation anchor"); source.replace(at,before.size(),after); return source;
}
int main() try {
    h::DynamicList list; check(!list.handle("dynamic.increment.projects").send(),"Unprepared dynamic event accepted");
    const auto retained = list.frame(0,"initial"); const auto retained_bytes = encode(retained);
    auto before_reverse = list.handle("dynamic.increment.projects"); list.mutate(event("reverse"));
    check(!before_reverse.send(),"Reverse kept a Hybrid snapshot handle current"); list.frame(1,"reverse");
    check(list.handle("dynamic.increment.projects").send(),"Fresh reordered click failed");
    auto frame = list.frame(2,"increment"); check(node(frame,"dynamic.card.projects").value == pc::Value{std::int64_t(13)},"Reorder targeted the wrong card");
    auto removed = list.handle("dynamic.increment.projects");
    list.mutate(event("erase","projects")); list.mutate(event("insert","projects","Fresh",7,0));
    check(!removed.send(),"Between-frame erase/reinsert revived a snapshot handle"); frame = list.frame(3,"remount");
    check(node(frame,"dynamic.card.projects").text == "Fresh: 7" && !removed.send(),"Remounted card inherited an old value/handle");
    auto fresh = list.handle("dynamic.increment.projects");
    rejects(list,[&] { list.mutate(event("insert","projects","Duplicate",1,0)); });
    rejects(list,[&] { list.mutate(event("insert","new","Bad",-1,0)); });
    rejects(list,[&] { list.mutate(event("insert","new","Bad",1,-1)); });
    rejects(list,[&] { list.mutate(event("insert","new","Bad",1,100)); });
    rejects(list,[&] { list.mutate(event("erase","absent")); });
    rejects(list,[&] { list.mutate(event("unknown")); });
    rejects(list,[&] { list.invalid_increment(); });
    rejects(list,[&] { (void)fresh.send(std::string("completed")); });
    check(fresh.send(),"Rejected update invalidated a still-current handle"); list.frame(4,"incremented");
    auto before_clear = list.handle("dynamic.increment.projects"); list.mutate(event("clear")); list.mutate(event("insert","projects","Again",2,0));
    check(!before_clear.send(),"Clear/reinsert revived an old handle"); list.frame(5,"cleared-remount");
    const auto before_style = encode(list.view.record_prepared()); const auto version = list.style().revision(); auto style_handle = list.handle("dynamic.increment.projects");
    bool missing = false;
    try { list.style().reload_file(GUI_HYBRID_DEFAULT_STYLE); } catch (const h::StyleError& error) { missing = error.code == "E_STYLE_LAYOUT" && error.message.starts_with("missing dynamic layout."); }
    check(missing && list.style().revision() == version && encode(list.view.record_prepared()) == before_style && style_handle.send(),"Missing dynamic style fields changed frame/event");
    list.frame(6,"style-rejected");
    std::ifstream input(GUI_HYBRID_DYNAMIC_STYLE,std::ios::binary); const std::string source((std::istreambuf_iterator<char>(input)),{});
    auto current = list.handle("dynamic.increment.projects");
    bool bad_range = false, bad_shape = false;
    try { list.style().reload(replace(source,"dynamic_row_pitch: 100;","dynamic_row_pitch: 0;"),"range.gstyle"); }
    catch (const h::StyleError& error) { bad_range = error.code == "E_STYLE_RANGE"; }
    try { list.style().reload(replace(source,"dynamic_row_y: 100;","dynamic_row_y: 1048576;"),"shape.gstyle"); }
    catch (const h::StyleError& error) { bad_shape = error.code == "E_STYLE_LAYOUT"; }
    check(bad_range && bad_shape && list.style().revision() == version && current.send(),"Invalid dynamic style invalidated current callback"); list.frame(7,"valid");
    const auto count = node(list.view.record_prepared(),"dynamic.card.projects").value;
    auto old_style_handle = list.handle("dynamic.increment.projects"); const auto changed = replace(source,"dynamic_row_width: 600;","dynamic_row_width: 640;");
    list.style().reload(changed,"changed.gstyle"); check(!old_style_handle.send(),"Changed dynamic style accepted stale event");
    bool prepare_required = false; try { (void)list.view.record_prepared(); } catch (const std::logic_error&) { prepare_required = true; }
    frame = list.frame(8,"changed"); check(prepare_required && node(frame,"dynamic.card.projects").bounds.width == 640 && node(frame,"dynamic.card.projects").value == count,"Dynamic style refresh lost value/geometry");
    const auto same_revision = list.style().revision(); auto same_handle = list.handle("dynamic.increment.projects");
    list.style().reload(changed+"\n// same declarations\n","same.gstyle"); check(list.style().revision() == same_revision && same_handle.send(),"Same dynamic style invalidated current event"); list.frame(9,"same");
    list.style().reload(source,"restored.gstyle"); frame = list.frame(10,"restored");
    check(node(frame,"dynamic.card.projects").bounds.width == 600 && encode(retained) == retained_bytes && node(retained,"dynamic.card.projects").text == "Projects: 12","Retained dynamic frame borrowed mutable model/style");
    h::DynamicList empty(std::vector<dynamic_input::Card>{}); check(empty.frame(0,"empty").nodes.size() == 2,"Empty dynamic list failed");
    empty.mutate(event("insert","alpha","Alpha",1,0)); empty.frame(1,"insert"); auto movable = empty.handle("dynamic.increment.alpha"); auto moved = std::move(empty);
    check(movable.send(),"Moving dynamic owner broke current callback"); bool moved_rejected = false;
    try { (void)empty.cards(); } catch (const std::logic_error&) { moved_rejected = true; } check(moved_rejected,"Moved-from dynamic owner accessible");
    moved.frame(2,"moved"); auto expired = moved.handle("dynamic.increment.alpha");
    { h::DynamicList temporary; temporary.frame(0,"temporary"); expired = temporary.handle("dynamic.increment.projects"); }
    check(!expired.send(),"Dynamic callback retained a destroyed owner");
    h::DynamicList maximum({{"maximum","Maximum",std::numeric_limits<int>::max()}}); maximum.frame(0,"maximum");
    rejects(maximum,[&] { (void)maximum.handle("dynamic.increment.maximum").send(); });
    for (auto bad : {std::vector<dynamic_input::Card>{{"duplicate","A",1},{"duplicate","B",2}}, std::vector<dynamic_input::Card>{{"","Empty",1}},
                    std::vector<dynamic_input::Card>{{"negative","Negative",-1}}, std::vector<dynamic_input::Card>{{"utf8",std::string(1,static_cast<char>(0xff)),1}}}) {
        bool caught = false; try { h::DynamicList invalid(std::move(bad)); } catch (const std::exception&) { caught = true; } check(caught,"Invalid initial dynamic model accepted");
    }
    std::vector<dynamic_input::Card> excessive;
    for (int index = 0; index < 2048; ++index) excessive.push_back({"item"+std::to_string(index),"Item",0});
    bool limited = false; try { h::DynamicList invalid(std::move(excessive)); } catch (const std::invalid_argument&) { limited = true; }
    check(limited,"Dynamic rows exceeded the bounded node budget");
    std::cout << "Hybrid dynamic ID/order/remount, rollback, external style/recovery, empty/overflow and owner lifetime contracts passed\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
