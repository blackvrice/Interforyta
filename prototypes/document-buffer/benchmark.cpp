#include "buffers.hpp"

#include <array>
#include <charconv>
#include <chrono>
#include <iostream>
#include <optional>

namespace {
namespace doc = graphics_ui::study::document;
using Clock = std::chrono::steady_clock;
constexpr std::size_t MiB = 1024 * 1024;
constexpr std::size_t read_block = 65536;
constexpr std::array<std::string_view, 5> operation_names{"local_edit", "distributed_edit", "read", "undo", "redo"};
enum class Kind { local, distributed, read, undo, redo, checkpoint };

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
std::uint64_t elapsed(Clock::time_point start) {
    const auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
    return static_cast<std::uint64_t>(std::max<std::int64_t>(1, duration));
}

struct Fingerprint {
    std::uint64_t value = 14695981039346656037ull;
    void byte(unsigned char c) noexcept { value = (value ^ c) * 1099511628211ull; }
    void integer(std::uint64_t number) noexcept {
        for (unsigned i = 0; i < 8; ++i) { byte(static_cast<unsigned char>(number)); number >>= 8; }
    }
    void text(std::string_view content) noexcept {
        integer(content.size());
        for (const auto c : content) byte(static_cast<unsigned char>(c));
    }
};

bool continuation(char c) { return (static_cast<unsigned char>(c) & 0xc0) == 0x80; }
std::size_t scalarBefore(std::string_view text, std::size_t position) {
    position = std::min(position, text.size());
    while (position < text.size() && continuation(text[position])) --position;
    return position;
}
std::size_t scalarAfter(std::string_view text, std::size_t position) {
    position = std::min(position, text.size());
    while (position < text.size() && continuation(text[position])) ++position;
    return position;
}

std::string corpus(std::size_t bytes) {
    // Valid UTF-8, with ASCII code, CJK, combining marks, emoji, RTL and
    // newlines. Only complete pattern instances are copied; the tail is ASCII.
    constexpr std::string_view line =
        "namespace editor { int value = 42; } // Korean \xed\x95\x9c\xea\xb8\x80 "
        "Japanese \xe6\xbc\xa2\xe5\xad\x97 Chinese \xe4\xb8\xad\xe6\x96\x87 "
        "e\xcc\x81 \xf0\x9f\x99\x82 RTL \xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d\n";
    std::string result;
    result.reserve(bytes);
    while (bytes - result.size() >= line.size()) result.append(line);
    result.append(bytes - result.size(), ' ');
    return result;
}
constexpr std::array<std::string_view, 8> inserts{
    "x", " // edit", "\xed\x95\x9c", "\xe6\xbc\xa2", "e\xcc\x81",
    "\xf0\x9f\x99\x82", "\n    return value;\n", "\xd7\xa9\xd7\x9c"};

struct Operation {
    Kind kind;
    std::size_t position{}, length{}, expected_size{};
    std::string insertion;
    std::size_t check_position{};
    std::string expected;
    std::size_t checkpoint{};
};
struct Trace {
    std::string initial;
    std::vector<Operation> operations;
    std::vector<std::string> checkpoints;
    std::uint64_t fingerprint{}, final_fingerprint{};
};

Trace makeTrace(std::size_t bytes, std::uint64_t seed, unsigned edits, bool every_checkpoint) {
    Trace trace;
    trace.initial = corpus(bytes);
    std::string reference = trace.initial;
    struct RefChange { std::size_t position; std::string removed, inserted; };
    std::vector<RefChange> history;
    std::size_t history_cursor{};
    std::uint64_t rng = seed;
    const auto random = [&] { return doc::random64(rng); };
    const auto checkpoint = [&] {
        trace.operations.push_back({Kind::checkpoint, 0, 0, reference.size(), {}, 0, {}, trace.checkpoints.size()});
        trace.checkpoints.push_back(reference);
    };
    const auto probe = [&](Operation& op, std::size_t position) {
        op.expected_size = reference.size();
        op.check_position = position > 32 ? position - 32 : 0;
        op.expected = reference.substr(op.check_position, 128);
    };
    const auto edit = [&](Kind kind, std::size_t position, std::size_t length, std::string_view inserted) {
        history.resize(history_cursor);
        history.push_back({position, reference.substr(position, length), std::string(inserted)});
        ++history_cursor;
        reference.replace(position, length, inserted);
        Operation op{kind, position, length, 0, std::string(inserted), 0, {}, 0};
        probe(op, position);
        trace.operations.push_back(std::move(op));
        if (every_checkpoint) checkpoint();
    };
    const auto read = [&](std::size_t around, unsigned sequence, bool local) {
        constexpr std::array<std::size_t, 3> lengths{64, 4096, read_block};
        const auto position = scalarBefore(reference, local ? std::min(around, reference.size()) :
            static_cast<std::size_t>(random() % (reference.size() + 1)));
        const auto length = std::min(lengths[sequence % lengths.size()], reference.size() - position);
        // Reads are byte ranges (viewport/lexing chunks), not editing offsets.
        trace.operations.push_back({Kind::read, position, length, reference.size(), {}, position, reference.substr(position, length), 0});
    };
    std::size_t caret = scalarBefore(reference, reference.size() / 2);
    for (unsigned phase = 0; phase < 2; ++phase) {
        for (unsigned i = 0; i < edits; ++i) {
            const bool local = phase == 0;
            std::size_t position;
            if (local) {
                const auto movement = random() % 97;
                if (random() & 1) position = std::min(reference.size(), caret + movement);
                else position = caret > movement ? caret - movement : 0;
            } else position = static_cast<std::size_t>(random() % (reference.size() + 1));
            position = scalarBefore(reference, position);
            const auto mode = random() % 3;
            // Verification keeps the small corpus fragmented rather than
            // quickly deleting it; the measured large trace uses 64-byte edits.
            const auto erase_limit = every_checkpoint ? 8u : 64u;
            const auto end = mode == 0 ? position : scalarAfter(reference,
                position + std::min<std::size_t>(1 + random() % erase_limit, reference.size() - position));
            const auto inserted = mode == 1 && end != position ? std::string_view{} : inserts[random() % inserts.size()];
            edit(local ? Kind::local : Kind::distributed, position, end - position, inserted);
            caret = position + inserted.size();
            read(caret, i, local);
        }
    }
    checkpoint();
    const auto undo_count = std::min<unsigned>(64, edits);
    for (unsigned i = 0; i < undo_count; ++i) {
        const auto& change = history[--history_cursor];
        reference.replace(change.position, change.inserted.size(), change.removed);
        Operation op{Kind::undo, change.position, change.inserted.size(), 0, {}, 0, {}, 0};
        probe(op, change.position);
        trace.operations.push_back(std::move(op));
        if (every_checkpoint) checkpoint();
    }
    checkpoint();
    for (unsigned i = 0; i < undo_count / 2; ++i) {
        const auto& change = history[history_cursor++];
        reference.replace(change.position, change.removed.size(), change.inserted);
        Operation op{Kind::redo, change.position, change.removed.size(), 0, {}, 0, {}, 0};
        probe(op, change.position);
        trace.operations.push_back(std::move(op));
        if (every_checkpoint) checkpoint();
    }
    checkpoint();
    Fingerprint id;
    id.text(trace.initial);
    for (const auto& op : trace.operations) {
        id.integer(static_cast<unsigned>(op.kind)); id.integer(op.position); id.integer(op.length);
        id.integer(op.expected_size); id.text(op.insertion); id.integer(op.check_position); id.text(op.expected);
        id.integer(op.checkpoint);
    }
    for (const auto& text : trace.checkpoints) id.text(text);
    trace.fingerprint = id.value;
    Fingerprint final;
    final.text(reference);
    trace.final_fingerprint = final.value;
    return trace;
}

template<class Buffer>
class Editor {
    struct Change {
        Change(std::size_t position, std::size_t length, std::string_view inserted, std::pmr::memory_resource* memory)
            : position(position), removed(length, '\0', memory), inserted(inserted, memory) {}
        std::size_t position;
        std::pmr::string removed, inserted;
    };
public:
    Editor(std::string_view initial, doc::Meter& document_memory, doc::Meter& history_memory)
        : buffer(initial, &document_memory), history_(&history_memory) {}
    void edit(std::size_t position, std::size_t count, std::string_view inserted) {
        doc::checkRange(buffer.size(), position, count);
        Change change(position, count, inserted, history_.get_allocator().resource());
        buffer.copyTo(position, std::span(change.removed));
        buffer.replace(position, count, inserted);
        history_.erase(history_.begin() + cursor_, history_.end());
        history_.push_back(std::move(change));
        ++cursor_;
    }
    bool undo() {
        if (!cursor_) return false;
        const auto& change = history_[cursor_ - 1];
        buffer.replace(change.position, change.inserted.size(), change.removed);
        --cursor_;
        return true;
    }
    bool redo() {
        if (cursor_ == history_.size()) return false;
        const auto& change = history_[cursor_];
        buffer.replace(change.position, change.removed.size(), change.inserted);
        ++cursor_;
        return true;
    }
    Buffer buffer;
private:
    std::pmr::vector<Change> history_;
    std::size_t cursor_{};
};

struct RunResult {
    std::array<std::vector<std::uint64_t>, operation_names.size()> samples;
    std::uint64_t init_ns{};
    std::size_t exact_bytes{}, checkpoint_count{}, probe_count{}, read_count{};
    std::size_t document_live{}, document_peak{}, document_allocations{};
    std::size_t history_live{}, history_peak{}, history_allocations{}, total_peak{};
    doc::Structure structure;
};

template<class Buffer>
RunResult run(const Trace& trace) {
    doc::MemoryLedger ledger;
    doc::Meter document_memory(ledger), history_memory(ledger);
    RunResult result;
    {
        const auto start = Clock::now();
        Editor<Buffer> editor(trace.initial, document_memory, history_memory);
        result.init_ns = elapsed(start);
        std::vector<char> scratch(read_block);
        const auto compare = [&](std::size_t position, std::string_view expected) {
            std::size_t checked{};
            while (checked < expected.size()) {
                const auto count = std::min(scratch.size(), expected.size() - checked);
                editor.buffer.copyTo(position + checked, std::span(scratch).first(count));
                require(std::string_view(scratch.data(), count) == expected.substr(checked, count), "exact byte oracle mismatch");
                checked += count;
            }
            result.exact_bytes += expected.size();
        };
        for (const auto& op : trace.operations) {
            if (op.kind == Kind::checkpoint) {
                require(editor.buffer.size() == op.expected_size && editor.buffer.structure().valid, "checkpoint structure/size mismatch");
                compare(0, trace.checkpoints.at(op.checkpoint));
                ++result.checkpoint_count;
                continue;
            }
            require(scratch.size() >= op.length || op.kind != Kind::read, "read fixture exceeded scratch");
            const auto start_op = Clock::now();
            switch (op.kind) {
            case Kind::local: case Kind::distributed: editor.edit(op.position, op.length, op.insertion); break;
            case Kind::read: editor.buffer.copyTo(op.position, std::span(scratch).first(op.length)); break;
            case Kind::undo: require(editor.undo(), "undo missing"); break;
            case Kind::redo: require(editor.redo(), "redo missing"); break;
            default: throw std::logic_error("unknown operation");
            }
            const auto duration = elapsed(start_op);
            result.samples[static_cast<std::size_t>(op.kind)].push_back(duration);
            require(editor.buffer.size() == op.expected_size, "operation size mismatch");
            if (op.kind == Kind::read) {
                require(std::string_view(scratch.data(), op.length) == op.expected, "timed range read mismatch");
                result.exact_bytes += op.expected.size(); ++result.read_count;
            } else { compare(op.check_position, op.expected); ++result.probe_count; }
        }
        result.structure = editor.buffer.structure();
        require(result.structure.valid, "final structure mismatch");
        result.document_live = document_memory.live; result.document_peak = document_memory.peak;
        result.document_allocations = document_memory.allocations;
        result.history_live = history_memory.live; result.history_peak = history_memory.peak;
        result.history_allocations = history_memory.allocations; result.total_peak = ledger.peak;
    }
    require(!document_memory.live && !history_memory.live && !ledger.live, "candidate/history allocations not retired");
    return result;
}

template<class Buffer>
void boundaries() {
    doc::MemoryLedger ledger;
    doc::Meter memory(ledger), history(ledger);
    {
        Editor<Buffer> editor("", memory, history);
        std::string oracle;
        auto compare = [&] {
            require(editor.buffer.size() == oracle.size() && editor.buffer.structure().valid, "boundary structure");
            std::string actual(oracle.size(), '\0');
            editor.buffer.copyTo(0, std::span(actual));
            require(actual == oracle, "boundary bytes");
        };
        const auto edit = [&](std::size_t position, std::size_t length, std::string_view inserted) {
            editor.edit(position, length, inserted);
            oracle.replace(position, length, inserted);
            compare();
        };
        compare();
        require(!editor.undo() && !editor.redo(), "empty history accepted undo/redo");
        const auto initial = corpus(17000);
        edit(0, 0, initial); // Force gap growth and multiple rope chunks.
        const auto first = scalarBefore(oracle, 4093), past = scalarAfter(oracle, 4195);
        edit(first, past - first, "longer insertion across chunk");
        edit(oracle.size(), 0, "\xf0\x9f\x99\x82");
        const auto before_delete = oracle;
        edit(0, oracle.size(), "");
        compare();
        require(editor.undo(), "whole delete undo");
        std::string restored(editor.buffer.size(), '\0');
        editor.buffer.copyTo(0, std::span(restored));
        require(restored == before_delete, "whole delete undo content");
        require(editor.redo() && editor.buffer.size() == 0, "whole delete redo");
        require(editor.undo(), "history branch preparation");
        editor.edit(0, editor.buffer.size(), "branch");
        oracle = "branch"; compare();
        require(!editor.redo(), "new edit did not retire redo branch");
        bool invalid_edit{}, invalid_read{};
        try { editor.edit(oracle.size() + 1, 0, "x"); } catch (const std::out_of_range&) { invalid_edit = true; }
        std::array<char, 2> destination{};
        try { editor.buffer.copyTo(oracle.size(), destination); } catch (const std::out_of_range&) { invalid_read = true; }
        require(invalid_edit && invalid_read, "bad ranges accepted");
        compare();
    }
    require(!ledger.live && !memory.live && !history.live, "boundary allocations leaked");
}

constexpr std::array<std::string_view, 4> candidates{"flat", "gap", "rope", "piece"};
RunResult candidateRun(std::string_view name, const Trace& trace) {
    if (name == "flat") return run<doc::FlatBuffer>(trace);
    if (name == "gap") return run<doc::GapBuffer>(trace);
    if (name == "rope") return run<doc::Rope>(trace);
    if (name == "piece") return run<doc::PieceTable>(trace);
    throw std::invalid_argument("unknown candidate");
}
void candidateBoundaries(std::string_view name) {
    if (name == "flat") boundaries<doc::FlatBuffer>();
    else if (name == "gap") boundaries<doc::GapBuffer>();
    else if (name == "rope") boundaries<doc::Rope>();
    else if (name == "piece") boundaries<doc::PieceTable>();
    else throw std::invalid_argument("unknown candidate");
}
std::uint64_t percentile(const std::vector<std::uint64_t>& sorted, unsigned p) {
    if (sorted.empty()) throw std::logic_error("empty sample");
    return sorted[(sorted.size() * p + 99) / 100 - 1];
}
void report(std::string_view candidate, std::size_t bytes, std::uint64_t seed, const Trace& trace, const RunResult& result) {
    std::cout << "{\"candidate\":\"" << candidate << "\",\"size_bytes\":" << bytes
        << ",\"seed\":" << seed << ",\"trace_fingerprint\":" << trace.fingerprint
        << ",\"final_fingerprint\":" << trace.final_fingerprint << ",\"status\":\"pass\""
        << ",\"init_ns\":" << result.init_ns
        << ",\"oracle\":{\"exact_bytes\":" << result.exact_bytes << ",\"checkpoints\":" << result.checkpoint_count
        << ",\"edit_probes\":" << result.probe_count << ",\"timed_reads\":" << result.read_count << "}"
        << ",\"memory\":{\"document_live_bytes\":" << result.document_live << ",\"document_peak_bytes\":" << result.document_peak
        << ",\"document_allocations\":" << result.document_allocations
        << ",\"history_live_bytes\":" << result.history_live << ",\"history_peak_bytes\":" << result.history_peak
        << ",\"history_allocations\":" << result.history_allocations << ",\"combined_peak_bytes\":" << result.total_peak << ",\"retired_bytes\":0}"
        << ",\"structure\":{\"elements\":" << result.structure.elements << ",\"depth\":" << result.structure.depth << "},\"latency_ns\":{";
    for (std::size_t i = 0; i < operation_names.size(); ++i) {
        if (i) std::cout << ',';
        const auto& samples = result.samples[i];
        auto sorted = samples;
        std::ranges::sort(sorted);
        std::cout << '"' << operation_names[i] << "\":{\"count\":" << samples.size()
            << ",\"p50\":" << percentile(sorted, 50) << ",\"p95\":" << percentile(sorted, 95)
            << ",\"p99\":" << percentile(sorted, 99) << ",\"samples\":[";
        for (std::size_t j = 0; j < samples.size(); ++j) {
            if (j) std::cout << ',';
            std::cout << samples[j];
        }
        std::cout << "]}";
    }
    std::cout << "}}\n";
}

void verify() {
    for (const auto name : candidates) candidateBoundaries(name);
    std::size_t exact_bytes{}, checkpoints{}, edits{}, reads{};
    constexpr std::array<std::uint64_t, 3> verification_seeds{3, 933, 715827883};
    for (const auto seed : verification_seeds) {
        const auto trace = makeTrace(16384, seed, 1024, true);
        for (const auto candidate : candidates) {
            const auto result = candidateRun(candidate, trace);
            exact_bytes += result.exact_bytes;
            checkpoints += result.checkpoint_count;
            edits += result.probe_count;
            reads += result.read_count;
        }
    }
    std::cout << "{\"document_buffer_contracts\":\"pass\",\"candidates\":4,\"seeds\":3,\"boundary_cases\":\"pass\","
        << "\"exact_checkpoints\":" << checkpoints << ",\"exact_bytes\":" << exact_bytes
        << ",\"edit_undo_redo_probes\":" << edits << ",\"timed_range_reads\":" << reads << ",\"retired_bytes\":0}\n";
}
std::uint64_t number(std::string_view input) {
    std::uint64_t value{};
    const auto result = std::from_chars(input.data(), input.data() + input.size(), value);
    if (result.ec != std::errc{} || result.ptr != input.data() + input.size()) throw std::invalid_argument("invalid integer");
    return value;
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--verify") { verify(); return 0; }
        if (argc != 5 || std::string_view(argv[1]) != "--benchmark")
            throw std::invalid_argument("usage: gui_document_buffer_study --verify | --benchmark flat|gap|rope|piece 1|10|100 SEED");
        const std::string_view candidate(argv[2]);
        const auto mib = number(argv[3]), seed = number(argv[4]);
        if (mib != 1 && mib != 10 && mib != 100) throw std::invalid_argument("unsupported document size");
        const auto trace = makeTrace(static_cast<std::size_t>(mib) * MiB, seed, 128, false);
        report(candidate, static_cast<std::size_t>(mib) * MiB, seed, trace, candidateRun(candidate, trace));
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "document buffer study: " << error.what() << '\n';
        return 1;
    }
}
