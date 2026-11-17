#include "row_staging.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <tuple>
namespace rs = graphics_ui::hybrid::row_study;
namespace pc = graphics_ui::prototype_contract;
#ifdef GUI_ROW_STAGING_SHARED
using Model = rs::SharedModel;
constexpr auto policy = "shared-rows";
#else
using Model = rs::WholeModel;
constexpr auto policy = "whole-model";
#endif
using List = rs::List<Model>;
void require(bool value,const char* message) { if (!value) throw std::runtime_error(message); }
std::string encode(const pc::Frame& frame) { std::ostringstream out; pc::detail::frame(out,frame); return out.str(); }
auto model(const List& list) {
    std::vector<std::tuple<std::string,std::string,int>> result;
    for (const auto& card : list.cards()) result.emplace_back(card.id,card.title,card.value); return result;
}
void reset() {
#ifdef GUI_ROW_STAGING_COUNTS
    rs::counts = {};
#endif
}
void write_counts() {
#ifdef GUI_ROW_STAGING_COUNTS
    const auto& c = rs::counts;
    std::cout << "{\"model_copies\":" << c.model_copies << ",\"root_refs_copied\":" << c.root_refs_copied << ",\"table_copies\":" << c.table_copies
              << ",\"pointer_slots_copied\":" << c.pointer_slots_copied << ",\"row_copies\":" << c.row_copies << ",\"row_fields_copied\":" << c.row_fields_copied << '}';
#else
    std::cout << "null";
#endif
}
template<class F> void rejects(List& list,F operation,bool partial = false) {
    const auto before = model(list); const auto frame = encode(list.view.record_prepared()); bool caught = false;
    try { operation(); } catch (const std::exception& error) {
        if (partial) require(std::string_view(error.what()) == "Probe partial-write rejection","Unexpected partial-write exception");
        caught = true;
    }
    require(caught && model(list) == before && encode(list.view.record_prepared()) == frame,"Rejected stage changed published model/frame");
}
int main(int argc,char** argv) try {
    require(argc == 3 && std::string_view(argv[1]) == "--size","usage: row-staging --size 8|32|128");
    const std::string arg = argv[2]; require(arg == "8" || arg == "32" || arg == "128","Unregistered row staging size");
    const int size = std::stoi(arg); std::vector<dynamic_input::Card> input;
    for (int index=0; index<size; ++index) input.push_back({"item-"+std::to_string(index),"Item "+std::to_string(index),index});
    reset(); auto list = std::make_unique<List>(std::move(input));
    std::cout << "{\"schema_version\":1,\"case_id\":\"p2-hybrid-row-staging-v1\",\"protocol_sha256\":\"" << GUI_ROW_STAGING_SHA
              << "\",\"policy\":\"" << policy << "\",\"probe\":\"";
#ifdef GUI_ROW_STAGING_COUNTS
    std::cout << "counts";
#else
    std::cout << "control";
#endif
    std::cout << "\",\"size\":" << size << ",\"input_policy\":\"preflight-type\",\"scope\":\"value-updates-only\",\"timings\":null,\"allocation_bytes\":null,\"steps\":[";
    const std::vector<std::string> phases{"initial","missing_handle","typed_rejected","missing_id_rejected","partial_write_rejected","incremented_last","incremented_first","idle"};
    pc::Frame retained;
    for (int index=0; index<static_cast<int>(phases.size()); ++index) {
        if (index) reset();
        if (index == 1) require(!list->handle("absent").send(),"Missing handle accepted");
        if (index == 2) rejects(*list,[&] { (void)list->handle("dynamic.increment.item-"+std::to_string(size-1)).send(std::string("bad")); });
        if (index == 3) rejects(*list,[&] { list->invalid_increment(); });
        if (index == 4) rejects(*list,[&] { list->partial_write(); },true);
        if (index == 5 || index == 6) require(list->handle("dynamic.increment.item-"+std::to_string(index==5 ? size-1 : 0)).send(),"Valid update after rollback failed");
        const auto frame = list->frame(index,phases[index]);
        require(frame.nodes.size() == static_cast<std::size_t>(size*2+2) && frame.paint.size() == static_cast<std::size_t>(size*4+3),"Row stage frame shape differs");
        require(frame.nodes[frame.nodes.size()-2].value == pc::Value{std::int64_t(size-1+(index>=5))} && frame.nodes[2].value == pc::Value{std::int64_t(index>=6)},"Row stage targeted the wrong ID");
        if (!index) retained = frame;
        if (index) std::cout << ',';
        std::cout << "{\"phase\":"; pc::detail::string(std::cout,phases[index]); std::cout << ",\"counters\":"; write_counts();
        std::cout << ",\"frame\":"; pc::detail::frame(std::cout,frame); std::cout << '}';
    }
    std::cout << "],\"execution\":{\"native_frames\":" << list->view.frames() << ",\"registered_typed_inputs\":" << list->view.typed_input_count()
              << ",\"style_revision\":" << list->style().revision() << ",\"style_load_attempts\":" << list->style().attempts() << ",\"style_load_successes\":" << list->style().successes() << '}';
    const auto wire = encode(retained); auto expired = list->handle("dynamic.increment.item-0"); reset(); list.reset();
    require(!expired.send() && encode(retained) == wire && retained.nodes[2].value == pc::Value{std::int64_t(0)},"Row stage owner/retained frame lifetime failed");
    std::cout << ",\"teardown_counters\":"; write_counts(); std::cout << ",\"teardown_rejected\":true,\"retained_frame_preserved\":true,\"rollback_checks\":3}\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
