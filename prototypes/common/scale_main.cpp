#include "dynamic_list.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <memory>
#ifdef GUI_DYNAMIC_BUILDER
namespace candidate = graphics_ui::cpp_builder;
#elif defined(GUI_DYNAMIC_HYBRID)
namespace candidate = graphics_ui::hybrid;
#else
namespace candidate = graphics_ui::declarative_dsl;
#endif
namespace pc = graphics_ui::prototype_contract;
using Clock = std::chrono::steady_clock;
void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
std::vector<dynamic_input::Card> cards(int size) {
    std::vector<dynamic_input::Card> result;
    for (int index = 0; index < size; ++index) result.push_back({"item-" + std::to_string(index), "Item " + std::to_string(index), index});
    return result;
}
std::string fingerprint(const std::string& bytes) {
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char byte : bytes) { hash ^= byte; hash *= 1099511628211ull; }
    std::ostringstream out; out << std::hex << std::setfill('0') << std::setw(16) << hash; return out.str();
}
template<class F> double timed(F operation) {
    const auto start = Clock::now(); operation(); return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}
int main(int argc, char** argv) try {
    require(argc >= 3 && argc <= 5, "usage: scale --size 8|32|128 [--check] [--comparison]");
    require(std::string_view(argv[1]) == "--size", "Missing --size");
    const std::string argument = argv[2];
    require(argument == "8" || argument == "32" || argument == "128", "Unregistered scale size");
    const int size = std::stoi(argument); bool check = false, comparison = false;
    for (int index = 3; index < argc; ++index) {
        const std::string_view option = argv[index];
        if (option == "--check" && !check) check = true;
        else if (option == "--comparison" && !comparison) comparison = true;
        else throw std::invalid_argument("Unknown or duplicate scale option");
    }
#ifndef GUI_SCALE_COMPARISON_SHA
    require(!comparison, "Comparison not enabled for this scale binary");
#endif
#ifdef GUI_DYNAMIC_HYBRID
    require(comparison, "Hybrid scale requires --comparison");
#endif
    const int warmup = check ? 1 : 3, count = check ? 2 : 13;
#ifdef GUI_DYNAMIC_BUILDER
    constexpr auto mode = "cpp-builder";
#elif defined(GUI_DYNAMIC_HYBRID)
    constexpr auto mode = "hybrid-cpp-style";
#elif defined(GUI_DSL_AOT)
    constexpr auto mode = "cpp-aot";
#else
    constexpr auto mode = "ast-interpreter";
#endif
    std::vector<std::string> witnesses;
    std::cout << std::setprecision(17) << "{\"schema_version\":1,\"case_id\":\"p2-authoring-scale-v1\",\"protocol_sha256\":\"" << GUI_SCALE_PROFILE_SHA
              << "\",\"mode\":\"" << mode << "\",\"size\":" << size << ",\"run_kind\":\"" << (check ? "check" : "pilot") << '"';
#ifdef GUI_SCALE_COMPARISON_SHA
    if (comparison) {
        std::cout << ",\"comparison_protocol_sha256\":\"" << GUI_SCALE_COMPARISON_SHA << "\",\"allocation_bytes\":null,\"execution_policy\":\"";
#ifdef GUI_DYNAMIC_BUILDER
        std::cout << "retained";
#elif defined(GUI_DYNAMIC_HYBRID)
        std::cout << "snapshot-style";
#else
        std::cout << (candidate::shared_scopes ? "shared-environment" : "copy-environment");
#endif
        std::cout << '"';
    }
#endif
#ifdef GUI_DSL_SCOPE_STUDY
    std::cout << ",\"scope_protocol_sha256\":\"" << GUI_SCOPE_PROFILE_SHA << "\",\"scope_policy\":\""
              << (candidate::shared_scopes ? "shared-environment" : "copy-environment") << "\",\"scope_probe\":\"";
#ifdef GUI_DSL_SCOPE_COUNTS
    std::cout << "counters\"";
#else
    std::cout << "timing\"";
#endif
#endif
    std::cout << ",\"samples\":[";
    for (int cycle = 0; cycle < count; ++cycle) {
#if !defined(GUI_DYNAMIC_BUILDER) && !defined(GUI_DYNAMIC_HYBRID)
        candidate::execution_counters = {};
        candidate::scope_counters = {};
#endif
        std::unique_ptr<candidate::DynamicList> list;
        const auto construct = timed([&] { list = std::make_unique<candidate::DynamicList>(cards(size)); });
        std::map<std::string, double> timings{{"construct_ms", construct}};
        std::vector<std::string> hashes;
        std::vector<std::size_t> byte_counts;
        for (int phase = 0; phase < 3; ++phase) {
            const std::string name = phase == 0 ? "initial" : phase == 1 ? "updated" : "idle";
            if (phase == 1) timings["dispatch_ms"] = timed([&] {
                require(list->handle("dynamic.increment.item-" + std::to_string(size - 1)).send(), "Scale row event was rejected");
            });
            timings[name + "_prepare_ms"] = timed([&] {
#ifdef GUI_DYNAMIC_BUILDER
                list->view.prepare(1440, 900);
#else
                list->view.prepare(phase, name);
#endif
            });
            pc::Frame frame;
            timings[name + "_record_ms"] = timed([&] {
#ifdef GUI_DYNAMIC_BUILDER
                frame = list->view.record_prepared("dashboard", phase, name);
#else
                frame = list->view.record_prepared();
#endif
            });
            require(frame.nodes.size() == static_cast<std::size_t>(size * 2 + 2) && frame.paint.size() == static_cast<std::size_t>(size * 4 + 3), "Scale node/paint count differs");
            require(frame.nodes[frame.nodes.size() - 2].value == pc::Value{std::int64_t(size - 1 + (phase > 0))}, "Scale last-ID update differs");
            std::string wire;
            timings[name + "_serialize_ms"] = timed([&] { std::ostringstream stream; pc::detail::frame(stream, frame); wire = stream.str(); });
            hashes.push_back(fingerprint(wire)); byte_counts.push_back(wire.size());
            if (cycle == 0) witnesses.push_back(wire);
        }
#ifdef GUI_DYNAMIC_BUILDER
        const auto counters = list->view.counters();
        require(counters->rebuilds == 2 && counters->created == static_cast<std::size_t>(size * 2 + 2) && counters->destroyed == 0, "Scale retained rebuild/reuse differs");
#endif
#ifdef GUI_DYNAMIC_HYBRID
        const auto native_frames = list->view.frames();
        const auto style_revision = list->style().revision();
        const auto style_attempts = list->style().attempts(), style_successes = list->style().successes();
        require(native_frames == 3 && style_revision == 1 && style_attempts == 1 && style_successes == 1, "Scale Hybrid execution/style counts differ");
        auto expired = list->handle("dynamic.increment.item-" + std::to_string(size - 1));
#endif
        list.reset();
#ifdef GUI_DYNAMIC_BUILDER
        require(counters->live == 0 && counters->created == counters->destroyed, "Scale retained teardown leaked");
#elif defined(GUI_DYNAMIC_HYBRID)
        require(!expired.send(), "Scale Hybrid event retained a destroyed owner");
#else
        require(candidate::execution_counters.frontend_calls == (std::string_view(mode) == "ast-interpreter" ? 1u : 0u)
            && candidate::execution_counters.interpreted_frames == (std::string_view(mode) == "ast-interpreter" ? 3u : 0u)
            && candidate::execution_counters.compiled_frames == (std::string_view(mode) == "cpp-aot" ? 3u : 0u), "Scale evaluation mode differs");
#endif
        if (cycle) std::cout << ',';
        std::cout << "{\"cycle\":" << cycle << ",\"warmup\":" << (cycle < warmup ? "true" : "false") << ",\"timings\":{";
        bool first = true;
        for (const auto& [key, value] : timings) { if (!first) std::cout << ','; first = false; pc::detail::string(std::cout, key); std::cout << ':' << value; }
        std::cout << "},\"independent_layout_ms\":null,\"frame_fnv1a64\":";
        pc::detail::array(std::cout, hashes, [&](const auto& value) { pc::detail::string(std::cout, value); });
        std::cout << ",\"serialized_bytes\":";
        pc::detail::array(std::cout, byte_counts, [&](auto value) { std::cout << value; });
        std::cout << ",\"nodes_per_frame\":" << size * 2 + 2 << ",\"paint_per_frame\":" << size * 4 + 3;
#ifdef GUI_DYNAMIC_BUILDER
        std::cout << ",\"frontend_calls\":0,\"interpreted_frames\":0,\"compiled_frames\":0,\"rebuilds\":2,\"created\":" << counters->created << ",\"destroyed\":" << counters->destroyed << ",\"live\":0";
#elif defined(GUI_DYNAMIC_HYBRID)
        std::cout << ",\"frontend_calls\":0,\"interpreted_frames\":0,\"compiled_frames\":0,\"rebuilds\":null,\"created\":null,\"destroyed\":null,\"live\":null"
                  << ",\"native_frames\":" << native_frames << ",\"style_revision\":" << style_revision << ",\"style_load_attempts\":" << style_attempts
                  << ",\"style_load_successes\":" << style_successes;
#else
        std::cout << ",\"frontend_calls\":" << candidate::execution_counters.frontend_calls << ",\"interpreted_frames\":" << candidate::execution_counters.interpreted_frames
                  << ",\"compiled_frames\":" << candidate::execution_counters.compiled_frames << ",\"rebuilds\":null,\"created\":null,\"destroyed\":null,\"live\":null";
#endif
#ifdef GUI_DSL_SCOPE_STUDY
        std::cout << ",\"scope_counters\":";
#ifdef GUI_DSL_SCOPE_COUNTS
        const auto& scope = candidate::scope_counters;
        std::cout << "{\"forks\":" << scope.forks << ",\"deep_environment_copies\":" << scope.deep_environment_copies
                  << ",\"collection_records_copied\":" << scope.collection_records_copied << ",\"scalar_bindings_copied\":" << scope.scalar_bindings_copied
                  << ",\"bindings_written\":" << scope.bindings_written << ",\"lookups\":" << scope.lookups << ",\"local_hits\":" << scope.local_hits
                  << ",\"global_hits\":" << scope.global_hits << ",\"missing_lookups\":" << scope.missing_lookups << '}';
#else
        std::cout << "null";
#endif
#endif
        std::cout << '}';
    }
    std::cout << "],\"witness_frames\":[";
    for (std::size_t index = 0; index < witnesses.size(); ++index) { if (index) std::cout << ','; std::cout << witnesses[index]; }
    std::cout << "]}\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
