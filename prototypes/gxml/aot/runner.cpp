#if GUI_AOT_MODE == 0
#include "native.hpp"
#elif GUI_AOT_MODE == 3
#include "topology.hpp"
#endif

#include "../settings_model.hpp"
#include <graphics-ui/core/document_ir.hpp>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iostream>
#include <limits>
#include <locale>

#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#endif

namespace {
using namespace graphics_ui::example;
using Clock = std::chrono::steady_clock;
using Ns = std::chrono::nanoseconds;

std::int64_t elapsed(Clock::time_point start) {
    return std::chrono::duration_cast<Ns>(Clock::now() - start).count();
}

std::optional<std::uint64_t> cpuTimeNs() {
#if defined(_WIN32)
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return {};
    const auto ticks = [](FILETIME time) {
        return (std::uint64_t{time.dwHighDateTime} << 32) | time.dwLowDateTime;
    };
    return (ticks(kernel) + ticks(user)) * 100;
#else
    const auto ticks = std::clock();
    if (ticks == std::clock_t{-1}) return {};
    return static_cast<std::uint64_t>(static_cast<double>(ticks) * 1e9 / CLOCKS_PER_SEC);
#endif
}

std::optional<std::uint64_t> peakWorkingSet() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS counters{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) return counters.PeakWorkingSetSize;
#endif
    return {};
}

std::string readPackage(std::string_view path) {
    if constexpr (GUI_AOT_MODE == 0) {
        require(path == "-", "Native candidate expects '-' for the embedded document");
        return {};
    }
    std::ifstream file(std::string(path), std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    require(size > 0 && static_cast<std::uint64_t>(size) <= document_ir_byte_limit, "Missing or oversized document package");
    std::string bytes(static_cast<std::size_t>(size), '\0');
    file.seekg(0);
    require(static_cast<bool>(file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))), "Could not read document package");
    return bytes;
}

Document materialize([[maybe_unused]] std::string_view bytes) {
#if GUI_AOT_MODE == 0
    return graphics_ui::generated::document_settings();
#elif GUI_AOT_MODE == 1
    return checked(loadDocumentIr(std::as_bytes(std::span(bytes))), "load binary").document;
#elif GUI_AOT_MODE == 2
    return checked(loadDocumentBytecode(std::as_bytes(std::span(bytes))), "load bytecode").document;
#elif GUI_AOT_MODE == 3
    return checked(loadDocumentHybrid(std::as_bytes(std::span(bytes)), graphics_ui::generated::topology_settings()),
                   "load hybrid").document;
#endif
}

struct Sample {
    std::int64_t materialize_ns, mount_ns, first_frame_ns, input_render_ns;
};

Sample execute(std::string_view bytes, std::ostream* trace = nullptr) {
    auto start = Clock::now();
    auto document = materialize(bytes);
    const auto materialize_ns = elapsed(start);

    SettingsModel model;
    start = Clock::now();
    auto session = checked(DocumentSession::create(std::move(document), [&](StateStore& store) { return model.attach(store); }),
                           "mount Settings");
    const auto mount_ns = elapsed(start);

    MockRenderer renderer;
    const auto frame = [&](std::string_view name, LayoutConstraints viewport = {}) {
        checked(session->render(viewport), "arrange the document");
        checked(renderer.replay(session->display()), "replay the document");
        if (!trace) return;
        snapshot(*trace, name, session->layout(), *renderer.recording());
        for (const auto& box : session->layout().boxes()) {
            *trace << "box " << box.component.generation() << " parent=";
            if (box.parent_index) *trace << *box.parent_index;
            else *trace << '-';
            rect(*trace << " bounds=", box.bounds) << " overflow=" << box.overflow.width << ',' << box.overflow.height;
            rect(*trace << " hit=", box.hit_bounds) << '\n';
        }
        *trace << "saves " << model.count() << '\n';
    };
    const auto pointer = [&](std::string_view id, PointerAction action) {
        const auto handle = checked(session->find(id), "resolve document id");
        const auto boxes = session->layout().boxes();
        require(handle.has_value(), "Missing input node");
        const auto found = std::ranges::find(boxes, *handle, &LayoutBox::component);
        require(found != boxes.end() && found->hit_bounds.width > 1 && found->hit_bounds.height > 1, "Input node is clipped");
        const auto& bounds = found->hit_bounds;
        return checked(session->pointer({action, 1, bounds.x + 1, bounds.y + 1, PointerButton::primary}), "dispatch pointer").handled;
    };

    start = Clock::now();
    frame("initial");
    const auto first_frame_ns = elapsed(start);

    start = Clock::now();
    require(pointer("username", PointerAction::down) && pointer("username", PointerAction::up), "Text input did not focus");
    frame("focused");
    require(checked(session->editText("username", {TextEditAction::replace_all, ""}), "clear name"), "Name was not cleared");
    frame("cleared");
    require(!pointer("save", PointerAction::down) && !pointer("save", PointerAction::up), "Disabled button handled a click");
    require(checked(session->editText("username", {TextEditAction::replace_all, "한글🙂"}), "edit name"), "Name was not published");
    frame("edited");
    require(pointer("save", PointerAction::down), "Button did not capture the pointer");
    frame("pressed");
    require(pointer("save", PointerAction::up), "Button did not save");
    frame("saved");
    checked(session->key({KeyAction::down, {enter_key}}), "activate focused Save with Enter");
    frame("narrow", {{0, 156}, {}});
    require(model.count() == 2, "Save count differs");
    return {materialize_ns, mount_ns, first_frame_ns, elapsed(start)};
}

void printOptional(std::optional<std::uint64_t> value) {
    if (value) std::cout << *value;
    else std::cout << "null";
}
} // namespace

int main(int argc, char** argv) try {
    std::cout.imbue(std::locale::classic());
    require(argc == 3 || argc == 4, "Usage: --trace package | --load package | --bench package samples");
    const std::string_view command = argv[1];
    const auto read_start = Clock::now();
    const auto bytes = readPackage(argv[2]);
    const auto read_ns = elapsed(read_start);
    if (command == "--load" && argc == 3) {
        std::cout << materialize(bytes).nodes.size() << '\n';
        return 0;
    }
    if (command == "--trace" && argc == 3) {
        std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
        execute(bytes, &std::cout);
        return 0;
    }
    require(command == "--bench" && argc == 4, "Invalid AOT runner command");
    const std::string_view count_argument = argv[3];
    unsigned count{};
    const auto end = count_argument.data() + count_argument.size();
    const auto converted = std::from_chars(count_argument.data(), end, count);
    require(converted.ec == std::errc{} && converted.ptr == end && count >= 1 && count <= 10000,
            "Expected 1 to 10000 measured iterations");
    const auto first = execute(bytes);
    for (int warmup = 0; warmup < 4; ++warmup) execute(bytes);
    std::vector<Sample> samples;
    samples.reserve(count);
    const auto cpu_start = cpuTimeNs();
    for (unsigned repeat = 0; repeat < count; ++repeat) samples.push_back(execute(bytes));
    const auto cpu_end = cpuTimeNs();
    const auto peak = peakWorkingSet();
    const auto print = [](const Sample& sample) {
        std::cout << '[' << sample.materialize_ns << ',' << sample.mount_ns << ',' << sample.first_frame_ns << ','
                  << sample.input_render_ns << ']';
    };
    std::cout << "{\"file_read_ns\":" << read_ns << ",\"peak_working_set_bytes\":";
    printOptional(peak);
    std::cout << ",\"process_cpu_ns\":";
    printOptional(cpu_end && cpu_start ? std::optional{*cpu_end - *cpu_start} : std::nullopt);
    std::cout << ",\"first_ns\":";
    print(first);
    std::cout << ",\"samples_ns\":[";
    for (std::size_t index = 0; index < samples.size(); ++index) {
        if (index) std::cout << ',';
        print(samples[index]);
    }
    std::cout << "]}\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
