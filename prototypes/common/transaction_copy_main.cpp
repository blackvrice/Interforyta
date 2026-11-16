#include "dynamic_list.hpp"
#include "transaction_probe.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <tuple>
#ifdef GUI_DYNAMIC_BUILDER
namespace candidate = graphics_ui::cpp_builder;
constexpr auto mode = "cpp-builder", policy = "retained";
#elif defined(GUI_DYNAMIC_HYBRID)
namespace candidate = graphics_ui::hybrid;
constexpr auto mode = "hybrid-cpp-style", policy = "snapshot-style";
#else
namespace candidate = graphics_ui::declarative_dsl;
constexpr auto policy = candidate::shared_scopes ? "shared-environment" : "copy-environment";
#ifdef GUI_DSL_AOT
constexpr auto mode = "cpp-aot";
#else
constexpr auto mode = "ast-interpreter";
#endif
#endif
namespace pc = graphics_ui::prototype_contract;
namespace probe = graphics_ui::transaction_probe;
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
std::string encode(const pc::Frame& frame) { std::ostringstream out; pc::detail::frame(out, frame); return out.str(); }
auto model(const candidate::DynamicList& list) {
    std::vector<std::tuple<std::string,std::string,int>> result;
    for (const auto& card : list.cards()) result.emplace_back(card.id,card.title,card.value);
    return result;
}
pc::Frame prepared(const candidate::DynamicList& list, int sequence, const std::string& name) {
#ifdef GUI_DYNAMIC_BUILDER
    return list.view.record_prepared("dashboard",sequence,name);
#else
    (void)sequence; (void)name; return list.view.record_prepared();
#endif
}
void reset_probe() {
#ifdef GUI_MODEL_COPY_COUNTS
    probe::counters = {};
#endif
}
void write_counters() {
#ifdef GUI_MODEL_COPY_COUNTS
    const auto& c = probe::counters;
    std::cout << "{\"attempts\":" << c.attempts << ",\"copies\":" << c.copies << ",\"records\":" << c.records
              << ",\"fields\":" << c.fields << ",\"scalars\":" << c.scalars << ",\"unclassified\":" << c.unclassified << '}';
#else
    std::cout << "null";
#endif
}
template<class Operation> void rejects(candidate::DynamicList& list, int sequence, const std::string& name, Operation operation, bool partial = false) {
    const auto before = model(list); const auto wire = encode(prepared(list,sequence,name)); bool caught = false;
    try { operation(); } catch (const std::exception& error) {
        if (partial) require(std::string_view(error.what()) == "Probe partial-write rejection", "Unexpected partial-write failure");
        caught = true;
    }
    require(caught && model(list) == before && encode(prepared(list,sequence,name)) == wire, "Rejected operation changed model/prepared frame");
}
int main(int argc, char** argv) try {
    require(argc == 3 && std::string_view(argv[1]) == "--size", "usage: transaction-copy --size 8|32|128");
    const std::string argument = argv[2]; require(argument == "8" || argument == "32" || argument == "128", "Unregistered copy probe size");
    const int size = std::stoi(argument); std::vector<dynamic_input::Card> cards;
#if !defined(GUI_DYNAMIC_BUILDER) && !defined(GUI_DYNAMIC_HYBRID)
    candidate::execution_counters = {};
#endif
    for (int index = 0; index < size; ++index) cards.push_back({"item-"+std::to_string(index),"Item "+std::to_string(index),index});
    reset_probe(); auto list = std::make_unique<candidate::DynamicList>(std::move(cards));
    std::cout << "{\"schema_version\":1,\"case_id\":\"p2-model-transaction-copy-v1\",\"protocol_sha256\":\"" << GUI_MODEL_COPY_SHA
              << "\",\"mode\":\"" << mode << "\",\"size\":" << size << ",\"execution_policy\":\"" << policy << "\",\"probe\":\"";
#ifdef GUI_MODEL_COPY_COUNTS
    std::cout << "counts";
#else
    std::cout << "control";
#endif
    std::cout << '"';
#ifdef GUI_HYBRID_INPUT_STUDY
    std::cout << ",\"input_protocol_sha256\":\"" << GUI_HYBRID_INPUT_SHA << "\",\"input_policy\":\"";
#ifdef GUI_HYBRID_PREFLIGHT_INPUT
    std::cout << "preflight-type";
#else
    std::cout << "callback-type";
#endif
    std::cout << '"';
#endif
    std::cout << ",\"timings\":null,\"allocation_bytes\":null,\"steps\":[";
    const std::vector<std::string> phases{"initial","missing_handle","typed_rejected","missing_id_rejected","partial_write_rejected","incremented","idle"};
    pc::Frame retained;
    for (int index = 0; index < static_cast<int>(phases.size()); ++index) {
        if (index) reset_probe();
        const auto& name = phases[index];
        if (index == 1) require(!list->handle("absent").send(), "Missing handle accepted");
        if (index == 2) rejects(*list,index-1,phases[index-1],[&] { (void)list->handle("dynamic.increment.item-"+std::to_string(size-1)).send(std::string("unexpected")); });
        if (index == 3) rejects(*list,index-1,phases[index-1],[&] { list->invalid_increment(); });
        if (index == 4) rejects(*list,index-1,phases[index-1],[&] { list->probe_reject_after_write(); },true);
        if (index == 5) require(list->handle("dynamic.increment.item-"+std::to_string(size-1)).send(), "Fresh increment after rejection failed");
        const auto frame = list->frame(index,name);
        if (!index) retained = frame;
        require(frame.nodes.size() == static_cast<std::size_t>(size*2+2) && frame.paint.size() == static_cast<std::size_t>(size*4+3), "Copy probe frame shape differs");
        require(frame.nodes[frame.nodes.size()-2].value == pc::Value{std::int64_t(size-1+(index>=5))}, "Copy probe last-ID value differs");
        if (index) std::cout << ',';
        std::cout << "{\"phase\":"; pc::detail::string(std::cout,name);
        std::cout << ",\"counters\":"; write_counters(); std::cout << ",\"frame\":"; pc::detail::frame(std::cout,frame); std::cout << '}';
    }
    std::cout << "],\"execution\":{";
#ifdef GUI_DYNAMIC_HYBRID
    std::cout << "\"frontend_calls\":0,\"interpreted_frames\":0,\"compiled_frames\":0,\"native_frames\":" << list->view.frames()
              << ",\"style_revision\":" << list->style().revision() << ",\"style_load_attempts\":" << list->style().attempts()
              << ",\"style_load_successes\":" << list->style().successes();
#elif defined(GUI_DYNAMIC_BUILDER)
    std::cout << "\"frontend_calls\":0,\"interpreted_frames\":0,\"compiled_frames\":0";
#else
    std::cout << "\"frontend_calls\":" << candidate::execution_counters.frontend_calls << ",\"interpreted_frames\":" << candidate::execution_counters.interpreted_frames
              << ",\"compiled_frames\":" << candidate::execution_counters.compiled_frames;
#endif
    std::cout << '}';
#ifdef GUI_HYBRID_INPUT_STUDY
    std::cout << ",\"registered_typed_inputs\":" << list->view.typed_input_count();
#endif
    const auto retained_bytes = encode(retained); auto expired = list->handle("dynamic.increment.item-"+std::to_string(size-1));
    reset_probe(); list.reset(); require(!expired.send() && encode(retained) == retained_bytes, "Copy probe owner/frame lifetime failed");
    require(retained.nodes[retained.nodes.size()-2].value == pc::Value{std::int64_t(size-1)}, "Retained initial frame changed after update");
    std::cout << ",\"teardown_counters\":"; write_counters();
    std::cout << ",\"teardown_rejected\":true,\"retained_frame_preserved\":true,\"rollback_checks\":3}\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
