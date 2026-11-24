#include "app.hpp"
#include "layout.generated.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
namespace dsl = graphics_ui::declarative_dsl;
namespace pc = dsl::pc;

std::string read_intermediate(const char* path) {
    if (!std::filesystem::is_regular_file(path) || std::filesystem::file_size(path) > 131072)
        throw std::invalid_argument("Expected a bounded preview intermediate");
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("Could not open preview intermediate");
    return std::string(std::istreambuf_iterator<char>(stream), {});
}

dsl::Session session(bool native, std::string_view source) {
    auto environment = dsl::settings_environment();
    auto actions = dsl::settings_actions();
    if (native) return dsl::Session(dsl::generated::compiled_layout(), std::move(environment), std::move(actions));
    return dsl::Session(source, "layout.gui", std::move(environment), std::move(actions));
}

void run_example(bool native, std::string_view source) {
    auto settings = session(native, source);
    std::vector<pc::Frame> frames{settings.frame(0, "initial")};
    const auto apply = [&](const char* id, const char* event, pc::Value value, bool expected) {
        if (settings.handle(id).send(value) != expected)
            throw std::runtime_error("GXML command acceptance differs");
        frames.push_back(settings.frame(static_cast<int>(frames.size()), event));
    };
    apply("settings-username", "clear", std::string{}, true);
    apply("settings-save", "invalid_save", {}, false);
    apply("settings-username", "edit", std::string{"한글🙂"}, true);
    apply("settings-save", "save", {}, true);
    std::cout << "{\"frontend_calls\":" << dsl::execution_counters.frontend_calls << ",\"save_count\":";
    pc::detail::scalar(std::cout, settings.environment().values.at("save_count"));
    std::cout << ",\"frames\":";
    pc::detail::array(std::cout, frames, [](const auto& frame) { pc::detail::frame(std::cout, frame); });
    std::cout << "}\n";
}

void benchmark(bool native, std::string_view source) {
    using Clock = std::chrono::steady_clock;
    constexpr int warmups = 16, samples = 96;
    std::vector<std::int64_t> durations;
    durations.reserve(samples);
    for (int i = 0; i < warmups + samples; ++i) {
        const auto start = Clock::now();
        auto settings = session(native, source);
        settings.prepare(0, "initial");
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
        if (settings.record_prepared().nodes.size() != 5) throw std::runtime_error("Wrong benchmark frame");
        if (i >= warmups) durations.push_back(elapsed);
    }
    std::cout << "{\"warmups\":" << warmups << ",\"frontend_calls\":" << dsl::execution_counters.frontend_calls
              << ",\"samples_ns\":";
    pc::detail::array(std::cout, durations, [](auto value) { std::cout << value; });
    std::cout << "}\n";
}
} // namespace

int main(int argc, char** argv) try {
    const bool timing = argc > 1 && std::string_view(argv[1]) == "--bench";
    const int mode = timing ? 2 : 1;
    const bool native = argc == mode + 1 && std::string_view(argv[mode]) == "--aot";
    if (!native && !(argc == mode + 2 && std::string_view(argv[mode]) == "--preview"))
        throw std::invalid_argument("Usage: gui_gxml_study [--bench] --aot | --preview layout.gui");
    const auto source = native ? std::string{} : read_intermediate(argv[mode + 1]);
    if (timing) benchmark(native, source);
    else run_example(native, source);
    return std::cout ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
