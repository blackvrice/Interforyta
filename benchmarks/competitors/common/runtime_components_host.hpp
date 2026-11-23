#pragma once

#include "runtime_components_fixture.hpp"
#include "runtime_components_frame.hpp"
#include "runtime_components_phases.hpp"
#include "runtime_components_observer.hpp"
#ifdef _WIN32
#include "runtime_components_preview.hpp"
#include <psapi.h>
#endif
#include <array>
#include <cstdint>
#include <charconv>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string_view>
#include <utility>

namespace r4 {
using namespace component_fixture;
using graphics_ui::research::ComponentWorkload;

#ifdef _WIN32
struct ProcessResources {
    std::uint64_t kernel_100ns = 0;
    std::uint64_t user_100ns = 0;
    std::size_t private_bytes = 0;
    std::size_t working_set_bytes = 0;

    static ProcessResources read() {
        FILETIME created{}, exited{}, kernel{}, user{};
        PROCESS_MEMORY_COUNTERS_EX memory{};
        memory.cb = sizeof(memory);
        if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user) ||
            !K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), memory.cb))
            throw std::runtime_error("R4 process CPU or memory query failed");
        const auto ticks = [](const FILETIME& value) -> std::uint64_t {
            return (std::uint64_t{value.dwHighDateTime} << 32) | value.dwLowDateTime;
        };
        return {ticks(kernel), ticks(user), memory.PrivateUsage, memory.WorkingSetSize};
    }

    void write(std::ostream& out) const {
        out << "{\"kernel_100ns\":" << kernel_100ns << ",\"user_100ns\":" << user_100ns
            << ",\"private_bytes\":" << private_bytes << ",\"working_set_bytes\":" << working_set_bytes << '}';
    }
};
#endif

struct Unit {
    int id, version;
    std::string label;
};
struct Bounds {
    double x, y, width, height;
};

inline int read_integer(std::string_view text) {
    int value = 0;
    const auto end = text.data() + text.size();
    const auto [ptr, error] = std::from_chars(text.data(), end, value);
    if (error != std::errc{} || ptr != end)
        throw std::runtime_error("R4 invalid integer: " + std::string(text));
    return value;
}

class Observation {
    std::vector<int> probe_ids_;
    std::vector<bool> seen_;
    struct Probe {
        Unit unit;
        Bounds bounds;
    };
    std::vector<Probe> probes_;
    std::optional<double> top_;
    int count_ = 0;
    int columns_ = 0;

public:
    double width = 0;
    double content_height = 0;

    Observation(std::size_t count, std::vector<int> probe_ids)
        : probe_ids_(std::move(probe_ids)), seen_(count) {}

    template<class ReadUnit>
    void item(int id, Bounds bounds, ReadUnit read_unit) {
        if (id < 0 || static_cast<std::size_t>(id) >= seen_.size() || seen_[id])
            throw std::runtime_error("R4 unexpected or duplicate native unit ID: " + std::to_string(id));
        if (!std::isfinite(bounds.y))
            throw std::runtime_error("R4 nonfinite native row coordinate");
        seen_[id] = true;
        ++count_;
        if (!top_ || bounds.y < *top_ - geometry_tolerance) {
            top_ = bounds.y;
            columns_ = 0;
        }
        if (std::abs(bounds.y - *top_) <= geometry_tolerance)
            ++columns_;
        if (std::ranges::binary_search(probe_ids_, id))
            probes_.push_back({read_unit(), bounds});
    }

    void verify(int expected_width, const ComponentWorkload& domain) {
        const auto close = [](double actual, double expected) {
            return std::isfinite(actual) && std::abs(actual - expected) <= geometry_tolerance;
        };
        if (width != expected_width || count_ != static_cast<int>(domain.size()) ||
            columns_ != domain.columns() || !close(content_height, domain.content_height())) {
            std::ostringstream details;
            details << "R4 grid width/count/columns/height observed " << width << '/' << count_
                    << '/' << columns_ << '/' << content_height << ", expected " << expected_width
                    << '/' << domain.size() << '/' << domain.columns() << '/' << domain.content_height();
            throw std::runtime_error(details.str());
        }
        std::ranges::sort(probes_, {}, [](const Probe& probe) { return probe.unit.id; });
        if (probes_.size() != probe_ids_.size())
            throw std::runtime_error("R4 missing native probes");
        for (std::size_t i = 0; i < probes_.size(); ++i) {
            const auto& [unit, box] = probes_[i];
            const auto expected = domain.probe(probe_ids_[i]);
            if (unit.id != probe_ids_[i] || unit.version != static_cast<int>(expected.version) ||
                unit.label != expected.label || !close(box.x, expected.x) || !close(box.y, expected.y) ||
                !close(box.width, expected.width) || !close(box.height, expected.height)) {
                std::ostringstream details;
                details << "R4 probe " << probe_ids_[i] << " observed id/version/label/bounds "
                        << unit.id << '/' << unit.version << '/' << unit.label << '/'
                        << box.x << ',' << box.y << ',' << box.width << ',' << box.height;
                throw std::runtime_error(details.str());
            }
        }
    }

    void write(std::ostream& out) const {
        out << "{\"width\":" << width << ",\"columns\":" << columns_
            << ",\"content_height\":" << content_height << ",\"observed_unit_count\":" << count_
            << ",\"probes\":[";
        bool first = true;
        for (const auto& [unit, box] : probes_) {
            if (!first)
                out << ',';
            first = false;
            out << "{\"id\":" << unit.id << ",\"version\":" << unit.version
                << ",\"label\":" << std::quoted(unit.label) << ",\"x\":" << box.x << ",\"y\":"
                << box.y << ",\"width\":" << box.width << ",\"height\":" << box.height << '}';
        }
        out << "]}";
    }
};

inline Unit input_unit(const ComponentWorkload& domain, int index) {
    auto probe = domain.probe(index);
    return {index, static_cast<int>(probe.version), std::move(probe.label)};
}

enum class Mode { headless, capture, offscreen_pilot, offscreen_phases, offscreen_observer, preview_check, preview, invalid };

inline Mode mode_for(int argc, char** argv) {
    if (argc == 2)
        return Mode::headless;
    if (argc == 4 && std::string_view(argv[2]) == "--capture")
        return Mode::capture;
    if (argc == 4 && std::string_view(argv[2]) == "--offscreen-pilot")
        return Mode::offscreen_pilot;
    if (argc == 4 && std::string_view(argv[2]) == "--offscreen-phases")
        return Mode::offscreen_phases;
#ifdef _WIN32
    if (argc == 5 && std::string_view(argv[2]) == "--offscreen-observer")
        return Mode::offscreen_observer;
    if (argc == 4 && std::string_view(argv[2]) == "--preview-check")
        return Mode::preview_check;
    if (argc == 3 && std::string_view(argv[2]) == "--preview")
        return Mode::preview;
#endif
    return Mode::invalid;
}

struct RgbProof {
    std::array<int, 3> canvas;
    std::array<int, 3> first_card;
    int first_card_ink = 0;
};

inline RgbProof prove_rgb(const RgbFrame& frame, int width, bool destroyed) {
    if (frame.width != width || frame.pixels.size() != static_cast<std::size_t>(width) * frame_height * 3)
        throw std::runtime_error("R4 pilot RGB size differs");
    const auto pixel = [&](int x, int y) -> std::array<int, 3> {
        const auto i = (static_cast<std::size_t>(y) * width + x) * 3;
        return {frame.pixels[i], frame.pixels[i + 1], frame.pixels[i + 2]};
    };
    constexpr std::array<int, 3> canvas{17, 24, 39};
    constexpr std::array<int, 3> card{32, 39, 55};
    RgbProof proof{pixel(0, 0), pixel(grid.padding + 2, grid.padding + 2)};
    if (proof.canvas != canvas || proof.first_card != (destroyed ? canvas : card))
        throw std::runtime_error("R4 pilot RGB background or first card differs");
    if (destroyed) {
        for (std::size_t i = 0; i < frame.pixels.size(); i += 3)
            if (frame.pixels[i] != canvas[0] || frame.pixels[i + 1] != canvas[1] || frame.pixels[i + 2] != canvas[2])
                throw std::runtime_error("R4 pilot destroy retained rendered content");
    } else {
        const int columns = width >= grid.breakpoint ? grid.wide_columns : grid.narrow_columns;
        const int cell_width = (width - 2 * grid.padding - (columns - 1) * grid.gap) / columns;
        const int center = grid.padding + cell_width / 2;
        for (int y = grid.padding + 12; y < grid.padding + grid.cell_height - 12; ++y)
            for (int x = center - 110; x < center + 110; ++x)
                if (std::ranges::min(pixel(x, y)) >= 180)
                    ++proof.first_card_ink;
        if (proof.first_card_ink < 20)
            throw std::runtime_error("R4 pilot first card has no rendered text");
    }
    return proof;
}

template<class Adapter>
int check(int argc, char** argv, PhaseClock::time_point entry) {
    using Clock = PhaseClock;
    using Milliseconds = std::chrono::duration<double, std::milli>;
    int count = 0;
    int cycle = 0;
    std::string_view operation = "setup";
    std::ostringstream samples;
    samples << std::setprecision(17);
    bool complete = false;
    bool window_presented = false;
    std::vector<std::string_view> preview_checks;
    struct PreviewStage {
        std::string_view name, action;
        Clock::time_point request, rgb_ready, gdi_complete, advance_accepted;
    };
    std::vector<PreviewStage> preview_stages;
    const auto mode = mode_for(argc, argv);
    const bool interactive = mode == Mode::preview;
    const bool rgb_pilot = mode == Mode::offscreen_pilot;
    const bool phases = mode == Mode::offscreen_phases;
    const bool observer = mode == Mode::offscreen_observer;
    const bool measured_rgb = rgb_pilot || phases || observer;
    const std::string_view profile_name = observer ? argv[4] : "";
    Clock::time_point adapter_begin{}, adapter_ready{}, first_request{}, first_rgb{}, first_verified{};
    const int warmups = observer ? 3 : interactive ? 0 : warmup_cycles;
    const int measured = observer ? 8 : interactive ? 1 : sample_cycles;
    std::optional<std::filesystem::path> frames;
    try {
        if (mode == Mode::capture || mode == Mode::preview_check || measured_rgb)
            frames = argv[3];
        else if (mode == Mode::invalid)
            throw std::runtime_error("Usage: gui_components_<framework> <100|1000|10000> "
                                     "[--capture new-directory | --offscreen-pilot new-directory | --offscreen-phases new-directory | "
                                     "--offscreen-observer new-directory <none|resources|gpu|work|all> | --preview-check new-directory | --preview]");
        const auto profile = observer ? observer_profile(profile_name) : ObserverProfile{};
        if (observer)
            renderer_work_enabled = profile.work;
        count = read_integer(argv[1]);
        if (std::ranges::find(counts, count) == counts.end())
            throw std::runtime_error("R4 unregistered unit count");
        if (frames && !std::filesystem::create_directory(*frames))
            throw std::runtime_error("R4 capture directory must be new");
        if (phases)
            adapter_begin = Clock::now();
        Adapter adapter(mode != Mode::headless);
        if (phases)
            adapter_ready = Clock::now();
#ifdef _WIN32
        std::optional<PreviewWindow> preview;
        if (interactive || mode == Mode::preview_check)
            preview.emplace();
#endif
        std::vector<std::pair<std::string_view, RgbFrame>> warmup_frames;
        if (measured_rgb)
            warmup_frames.reserve(4);
        bool first = true;
        for (; cycle < warmups + measured; ++cycle) {
            ComponentWorkload domain(count, wide_width, grid);
            std::vector<Unit> initial;
            initial.reserve(count);
            for (int i = 0; i < count; ++i)
                initial.push_back(input_unit(domain, i));
            const std::vector<int> base_ids{0, count / 2, count - 1};

            auto sample = [&](std::string_view name, int width, std::vector<int> ids, auto request) {
                operation = name;
                Observation observation(domain.size(), std::move(ids));
                if (renderer_work_enabled)
                    renderer_work_counters = RendererWork{"measured"};
#ifdef _WIN32
                std::optional<ProcessResources> resources_before, resources_after;
                std::optional<std::int64_t> resource_before_ns, resource_after_ns;
                if (rgb_pilot || profile.resources) {
                    const ObservedCall timer(observer ? &resource_before_ns : nullptr);
                    resources_before = ProcessResources::read();
                }
#endif
                const auto start = Clock::now();
                request();
                const auto dispatched = Clock::now();
                Clock::time_point layout_hook_end{};
                if constexpr (requires { adapter.prepare_observation(); }) {
                    adapter.prepare_observation();
                    if (phases)
                        layout_hook_end = Clock::now();
                }
                adapter.observe(observation);
                const auto queried_at = phases ? Clock::now() : Clock::time_point{};
                observation.verify(width, domain);
                const auto observed_at = Clock::now();
                const double observed = Milliseconds(observed_at - start).count();
                if (observed <= 0 || observed > timeout_ms)
                    throw std::runtime_error("R4 observation outside timing contract: " +
                                             std::to_string(observed) + " ms");
                double render_ms = 0;
                double request_to_rgb_ms = 0;
                std::optional<RgbFrame> rgb;
                std::optional<RgbProof> proof;
                RenderMarks marks;
                GlObservedCalls gl_calls;
                Clock::time_point render_start{}, rgb_ready{}, verified{};
                if (measured_rgb) {
                    render_start = Clock::now();
                    rgb.emplace(adapter.render_frame(width, rgb_pilot || profile.gpu, phases ? &marks : nullptr,
                                                     observer ? &gl_calls : nullptr));
                    rgb_ready = Clock::now();
                    render_ms = Milliseconds(rgb_ready - render_start).count();
                    request_to_rgb_ms = Milliseconds(rgb_ready - start).count();
#ifdef _WIN32
                    if (rgb_pilot || profile.resources) {
                        {
                            const ObservedCall timer(observer ? &resource_after_ns : nullptr);
                            resources_after = ProcessResources::read();
                        }
                        if (resources_after->kernel_100ns < resources_before->kernel_100ns ||
                            resources_after->user_100ns < resources_before->user_100ns)
                            throw std::runtime_error("R4 process CPU counters decreased");
                    }
#endif
                    if (render_ms <= 0 || render_ms > timeout_ms || request_to_rgb_ms > 2 * timeout_ms) {
                        throw std::runtime_error("R4 RGB capture outside timing contract (observed_ms=" +
                                                 std::to_string(observed) + ", render_readback_ms=" +
                                                 std::to_string(render_ms) + ", request_to_rgb_ms=" +
                                                 std::to_string(request_to_rgb_ms) + ")");
                    }
                    proof = prove_rgb(*rgb, width, name == "destroy");
                    if (phases) {
                        verified = Clock::now();
                        if (first) {
                            first_request = start;
                            first_rgb = rgb_ready;
                            first_verified = verified;
                        }
                    }
                }
                if (!first)
                    samples << ',';
                first = false;
                samples << "{\"cycle\":" << cycle << ",\"operation\":" << std::quoted(name)
                        << ",\"warmup\":" << (cycle < warmups ? "true" : "false")
                        << ",\"dispatch_ms\":" << Milliseconds(dispatched - start).count()
                        << ",\"observed_ms\":" << observed << ",\"observation\":";
                observation.write(samples);
                if (proof) {
                    const auto color = [&](const std::array<int, 3>& value) {
                        samples << '[' << value[0] << ',' << value[1] << ',' << value[2] << ']';
                    };
                    samples << ",\"render_readback_ms\":" << render_ms
                            << ",\"request_to_rgb_ms\":" << request_to_rgb_ms
                            << ",\"rgb_proof\":{\"width\":" << rgb->width << ",\"height\":" << frame_height
                            << ",\"bytes\":" << rgb->pixels.size() << ",\"canvas\":";
                    color(proof->canvas);
                    samples << ",\"first_card\":";
                    color(proof->first_card);
                    samples << ",\"first_card_ink\":" << proof->first_card_ink << '}';
                }
                if (rgb_pilot || profile.gpu) {
                    samples << ",\"gpu_timing\":";
                    rgb->gpu_timing.write(samples);
                }
                if (rgb_pilot || profile.work) {
                    samples << ",\"renderer_work\":";
                    rgb->renderer_work.write(samples);
                }
                if (phases) {
                    samples << ",\"phase_ns\":{\"request\":" << phase_ns(entry, start)
                            << ",\"dispatch\":" << phase_ns(entry, dispatched)
                            << ",\"layout_hook\":";
                    write_phase(samples, entry, layout_hook_end);
                    samples << ",\"query\":" << phase_ns(entry, queried_at)
                            << ",\"observe\":" << phase_ns(entry, observed_at)
                            << ",\"render_start\":" << phase_ns(entry, render_start)
                            << ",\"render_prepared\":" << phase_ns(entry, marks.prepared)
                            << ",\"draw_returned\":" << phase_ns(entry, marks.drawn)
                            << ",\"rgb_returned\":" << phase_ns(entry, rgb_ready)
                            << ",\"rgb_verified\":" << phase_ns(entry, verified) << '}';
                }
#ifdef _WIN32
                if (observer) {
                    samples << ",\"observer_calls_ns\":{\"resources_before_ns\":";
                    write_call_ns(samples, resource_before_ns);
                    samples << ",\"resources_after_ns\":";
                    write_call_ns(samples, resource_after_ns);
                    samples << ",\"gl\":";
                    gl_calls.write(samples);
                    samples << '}';
                }
                if (resources_before && resources_after) {
                    const double cpu_ms = static_cast<double>(
                        (resources_after->kernel_100ns - resources_before->kernel_100ns) +
                        (resources_after->user_100ns - resources_before->user_100ns)) / 10000.0;
                    samples << ",\"process_resources\":{\"before\":";
                    resources_before->write(samples);
                    samples << ",\"after\":";
                    resources_after->write(samples);
                    samples << ",\"cpu_ms\":" << cpu_ms << '}';
                }
#endif
                samples << '}';
                if (measured_rgb) {
                    if (cycle == 0)
                        warmup_frames.emplace_back(name, std::move(*rgb));
                    return;
                }
                if (cycle != 0 || (!frames && !interactive))
                    return;
                auto frame = adapter.render_frame(width);
#ifdef _WIN32
                if (mode == Mode::preview_check) {
                    auto painted = preview->hidden_readback(frame);
                    if (painted.pixels != frame.pixels)
                        throw std::runtime_error("R4 preview paint differs from renderer pixels");
                    frame = std::move(painted);
                }
                if (interactive) {
                    const auto ready = Clock::now();
                    const auto painted = preview->show(frame, Adapter::framework, name, count);
                    prove_rgb(frame, width, name == "destroy");
                    window_presented = true;
                    const auto input = preview->wait_for_action();
                    const auto action = input.action;
                    preview_stages.push_back({name, action_name(action), start, ready, painted, input.accepted});
                    const bool closed = action == PreviewAction::escape || action == PreviewAction::close;
                    if (!advances(action) && !(closed && name == "destroy"))
                        throw std::runtime_error("R4 preview interrupted before completion");
                }
#endif
                if (frames)
                    write_rgb_frame(*frames / (std::string(name) + ".ppm"), frame);
            };

            sample("create", wide_width, base_ids, [&] { adapter.create(initial); });
            domain.resize(narrow_width);
            sample("narrow_layout", narrow_width, base_ids, [&] { adapter.narrow(); });
            const int target = cycle * 997 % count;
            domain.update(target, cycle + 1);
            const auto changed = input_unit(domain, target);
            auto update_ids = base_ids;
            const auto position = std::ranges::lower_bound(update_ids, target);
            if (position == update_ids.end() || *position != target)
                update_ids.insert(position, target);
            sample("state_update", narrow_width, update_ids, [&] { adapter.update(changed); });
            domain.destroy();
            sample("destroy", narrow_width, {}, [&] { adapter.destroy(); });
        }
        for (const auto& [name, frame] : warmup_frames)
            write_rgb_frame(*frames / (std::string(name) + ".ppm"), frame);
#ifdef _WIN32
        if (mode == Mode::preview_check)
            preview_checks = preview->verify_hidden_input();
#endif
        complete = true;
    } catch (const std::exception& error) {
        std::cerr << "R4 " << Adapter::framework << " cycle " << cycle << ' ' << operation
                  << ": " << error.what() << '\n';
    }
    const auto execution = mode == Mode::preview ? "window-preview" :
        mode == Mode::preview_check ? "win32-preview-correctness" :
        phases ? "offscreen-phases" :
        observer ? "offscreen-observer" :
        rgb_pilot ? "offscreen-pilot" :
        mode == Mode::capture ? "offscreen-correctness" : "headless-correctness";
    std::cout << "{\"schema_version\":1,\"case_id\":\"r4-component-create-layout-state-v1\","
              << "\"framework\":" << std::quoted(Adapter::framework) << ",\"count\":" << count
              << ",\"pilot\":" << (interactive ? "false" : "true")
              << ",\"complete\":" << (complete ? "true" : "false")
              << ",\"warmup_cycles\":" << warmups << ",\"sample_cycles\":" << measured
              << ",\"virtualized\":false,\"observed_unit_scope\":" << std::quoted(Adapter::scope)
              << ",\"execution_mode\":" << std::quoted(execution)
              << ",\"window_presented\":" << (window_presented ? "true" : "false") << ",\"variant\":"
              << std::quoted(Adapter::variant)
              << ",\"render_backend\":";
    if (frames || interactive)
        std::cout << std::quoted(Adapter::capture_backend);
    else
        std::cout << "null";
    std::cout << ",\"presentation_path\":";
    if (mode == Mode::preview_check || interactive)
        std::cout << "\"win32-stretch-dibits\"";
    else
        std::cout << "null";
    if (rgb_pilot)
        std::cout << ",\"offscreen_protocol_id\":\"r4-offscreen-rgb-pilot-v1\","
                     "\"gpu_protocol_id\":\"r4-opengl-time-elapsed-v1\","
                     "\"renderer_work_protocol_id\":\"r4-opengl-backend-work-v1\"";
    if (observer)
        std::cout << ",\"observer_protocol_id\":\"r4-observer-ablation-v1\",\"observer_profile\":" << std::quoted(profile_name);
    if (phases) {
        std::cout << ",\"phase_protocol_id\":\"r4-offscreen-phases-v1\",\"startup_phase_ns\":{"
                  << "\"adapter_begin\":";
        write_phase(std::cout, entry, adapter_begin);
        std::cout << ",\"adapter_ready\":";
        write_phase(std::cout, entry, adapter_ready);
        std::cout << ",\"first_request\":";
        write_phase(std::cout, entry, first_request);
        std::cout << ",\"first_rgb\":";
        write_phase(std::cout, entry, first_rgb);
        std::cout << ",\"first_rgb_verified\":";
        write_phase(std::cout, entry, first_verified);
        std::cout << '}';
    }
#ifdef _WIN32
    if (rgb_pilot)
        std::cout << ",\"resource_protocol_id\":\"r4-win32-process-resources-v1\"";
#endif
    if (mode == Mode::preview_check) {
        std::cout << ",\"preview_input_source\":\"posted-win32-messages\",\"preview_input_checks\":[";
        for (std::size_t i = 0; i < preview_checks.size(); ++i)
            std::cout << (i ? "," : "") << std::quoted(preview_checks[i]);
        std::cout << ']';
    } else if (interactive) {
        std::cout << ",\"preview_input_source\":\"win32-window-message-queue\","
                     "\"preview_timing_protocol_id\":\"r4-win32-preview-gdi-v2\",\"display_scanout_ms\":null,\"preview_stages\":[";
        for (std::size_t i = 0; i < preview_stages.size(); ++i) {
            const auto& stage = preview_stages[i];
            std::cout << (i ? "," : "") << "{\"operation\":" << std::quoted(stage.name)
                      << ",\"gdi_paint_completed\":true,\"source_rgb_verified\":true,\"action\":" << std::quoted(stage.action)
                      << ",\"phase_ns\":{\"request\":" << phase_ns(entry, stage.request)
                      << ",\"rgb_ready\":" << phase_ns(entry, stage.rgb_ready)
                      << ",\"gdi_complete\":" << phase_ns(entry, stage.gdi_complete)
                      << ",\"advance_accepted\":";
            write_phase(std::cout, entry, stage.advance_accepted);
            std::cout << "}}";
        }
        std::cout << ']';
    }
    std::cout << ",\"layout_cpu_ms\":null,\"gpu_ms\":null,\"input_to_display_ms\":null,\"samples\":["
              << samples.str() << "]}\n";
    return complete ? 0 : 1;
}
}
