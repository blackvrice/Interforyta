#ifdef GUI_DYNAMIC_BUILDER
#include "dynamic_list.hpp"
namespace candidate = graphics_ui::cpp_builder;
#elif defined(GUI_DYNAMIC_HYBRID)
#include "dynamic_list.hpp"
namespace candidate = graphics_ui::hybrid;
#else
#include "dynamic_list.hpp"
namespace candidate = graphics_ui::declarative_dsl;
#endif
#include <iostream>
#include <optional>
#include <type_traits>
namespace pc = graphics_ui::prototype_contract;
void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
bool same_cards(const std::vector<dynamic_input::Card>& first, const std::vector<dynamic_input::Card>& second) {
    if (first.size() != second.size()) return false;
    for (std::size_t index = 0; index < first.size(); ++index)
        if (first[index].id != second[index].id || first[index].title != second[index].title || first[index].value != second[index].value) return false;
    return true;
}
template<class F> void rejects_without_change(candidate::DynamicList& list, F operation) {
    const auto before = list.cards(); bool rejected = false;
    try { operation(); } catch (const std::exception&) { rejected = true; }
    require(rejected && same_cards(before, list.cards()), "Mutation was not rejected transactionally");
}
int main(int argc, char**) try {
    require(argc == 1, "Dynamic candidate takes no expected recording input");
    using Handle = decltype(std::declval<candidate::DynamicList>().handle(""));
    std::map<std::string, Handle> saved;
    pc::Trace trace; trace.fixture_sha256 = dynamic_input::fixture_sha256;
#ifdef GUI_DYNAMIC_BUILDER
    trace.candidate = "cpp-builder";
    std::shared_ptr<const candidate::Counters> counters;
    std::optional<std::size_t> project_generation, latency_generation;
#elif defined(GUI_DYNAMIC_HYBRID)
    trace.candidate = "hybrid-cpp-style";
    std::uint64_t hybrid_frames{}, style_revision{}, style_attempts{}, style_successes{};
#else
    trace.candidate = "declarative-dsl"; candidate::execution_counters = {};
#endif
    int stale_rejections = 0, identity_checks = 0;
    {
        candidate::DynamicList list;
        int sequence = 0;
        for (const auto& event : dynamic_input::events()) {
            if (event.op == "click") require(list.handle("dynamic.increment." + event.key).send(), "Fresh row click rejected");
            else if (event.op == "reject_saved") {
                const auto before = list.cards();
                require(!saved.at(event.key).send() && same_cards(before, list.cards()), "Removed handle reached replacement model");
                ++stale_rejections;
            } else if (event.op != "none") list.mutate(event);
            auto frame = list.frame(sequence++, event.event);
            const auto model = list.cards(); std::size_t metrics = 0;
            for (const auto& node : frame.nodes) if (node.role == "metric") {
                const auto found = std::find_if(model.begin(), model.end(), [&](const auto& card) { return node.id == "dynamic.card." + card.id; });
                require(found != model.end() && node.value == pc::Value{std::int64_t(found->value)}, "Stale dynamic model binding"); ++metrics;
            }
            require(metrics == model.size(), "Dynamic instance count differs");
            trace.frames.push_back(std::move(frame));
            if (!event.save.empty()) saved.insert_or_assign(event.save, list.handle("dynamic.increment." + event.save));
#ifdef GUI_DYNAMIC_BUILDER
            counters = list.view.counters();
            if (event.event == "initial") project_generation = list.generation("dynamic.increment.projects");
            if (event.event == "increment_latency") latency_generation = list.generation("dynamic.increment.latency");
            if (event.event == "reverse") {
                require(project_generation == list.generation("dynamic.increment.projects"), "Reorder replaced retained identity"); ++identity_checks;
            }
            if (event.event == "reinsert_latency") {
                require(latency_generation != list.generation("dynamic.increment.latency"), "Remount reused removed identity"); ++identity_checks;
            }
            if (event.event == "reinsert_projects") {
                require(project_generation != list.generation("dynamic.increment.projects"), "Clear reused removed identity"); ++identity_checks;
            }
#else
            if (event.event == "reverse" || event.event == "reinsert_latency" || event.event == "reinsert_projects") {
                const auto before = list.cards();
                require(!saved.at("projects").send() && same_cards(before, list.cards()), "Old immediate snapshot stayed valid"); ++identity_checks;
            }
#endif
            if (event.event == "initial") rejects_without_change(list, [&] { (void)list.handle("dynamic.increment.projects").send(std::string("completed")); });
        }
        // Duplicate insertion and missing target must preserve the live domain model.
        const auto events = dynamic_input::events();
        const auto duplicate = std::find_if(events.begin(), events.end(), [](const auto& event) { return event.event == "reinsert_projects"; });
        require(duplicate != events.end(), "Missing duplicate insertion input");
        rejects_without_change(list, [&] { list.mutate(*duplicate); });
        rejects_without_change(list, [&] { list.invalid_increment(); });
#ifdef GUI_DYNAMIC_HYBRID
        hybrid_frames = list.view.frames(); style_revision = list.style().revision(); style_attempts = list.style().attempts(); style_successes = list.style().successes();
#endif
    }
    int teardown_rejections = 0;
    for (const auto& [id, handle] : saved) { (void)id; require(!handle.send(), "Destroyed owner still accepts callbacks"); ++teardown_rejections; }
    require(stale_rejections == 3 && identity_checks == 3 && teardown_rejections == 2 && trace.frames.size() == 14, "Dynamic scenario incomplete");
    pc::write_trace(std::cout, trace);
#ifdef GUI_DYNAMIC_BUILDER
    require(counters && counters->live == 0 && counters->created == counters->destroyed, "Retained instances leaked");
    std::cerr << "{\"dynamic_execution\":{\"mode\":\"cpp-builder\",\"frontend_calls\":0,\"interpreted_frames\":0,\"compiled_frames\":0,";
#elif defined(GUI_DYNAMIC_HYBRID)
    require(hybrid_frames == 14 && style_revision == 1 && style_attempts == 1 && style_successes == 1, "Hybrid dynamic frame/style path differs");
    std::cerr << "{\"dynamic_execution\":{\"mode\":\"hybrid-cpp-style\",\"frontend_calls\":0,\"interpreted_frames\":0,\"compiled_frames\":0,"
              << "\"style_revision\":" << style_revision << ",\"style_load_attempts\":" << style_attempts << ",\"style_load_successes\":" << style_successes << ',';
#else
#ifdef GUI_DSL_AOT
    require(candidate::execution_counters.frontend_calls == 0 && candidate::execution_counters.compiled_frames == 14 && candidate::execution_counters.interpreted_frames == 0, "AOT path differs");
    std::cerr << "{\"dynamic_execution\":{\"mode\":\"cpp-aot\",";
#else
    require(candidate::execution_counters.frontend_calls == 1 && candidate::execution_counters.interpreted_frames == 14 && candidate::execution_counters.compiled_frames == 0, "AST path differs");
    std::cerr << "{\"dynamic_execution\":{\"mode\":\"ast-interpreter\",";
#endif
    std::cerr << "\"frontend_calls\":" << candidate::execution_counters.frontend_calls << ",\"interpreted_frames\":" << candidate::execution_counters.interpreted_frames
              << ",\"compiled_frames\":" << candidate::execution_counters.compiled_frames << ',';
#endif
    std::cerr << "\"frames\":14,\"stale_rejections\":3,\"identity_checks\":3,\"teardown_rejections\":2,\"invalid_mutations_rejected\":2,\"bound_override_rejected\":1,";
#ifdef GUI_DYNAMIC_BUILDER
    std::cerr << "\"created\":" << counters->created << ",\"destroyed\":" << counters->destroyed << ",\"live\":0}}\n";
#else
    std::cerr << "\"created\":null,\"destroyed\":null,\"live\":null}}\n";
#endif
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
