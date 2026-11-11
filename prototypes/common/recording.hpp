#pragma once
#include <graphics-ui/research/fixtures.hpp>
#include <cstdint>
#include <map>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

// Experimental P2 wire records only. No UI objects, state propagation or layout engine.
namespace graphics_ui::prototype_contract {
inline constexpr std::string_view case_id = "p2-authoring-recording-v1";
using Value = std::variant<std::monostate, bool, std::int64_t, std::string>;
struct Rect { int x{}, y{}, width{}, height{}; };
struct Node {
    std::string id, role;
    Rect bounds;
    std::string text;
    Value value;
    bool enabled = true;
};
struct Paint {
    std::string op, node;
    Rect bounds;
    std::string color, text;
};
struct Frame {
    std::string workload;
    int sequence{};
    std::string event;
    int width{}, height{};
    std::vector<Node> nodes;
    std::vector<Paint> paint;
};
enum class Kind { candidate_recording, contract_reference };
struct Trace {
    Kind kind = Kind::candidate_recording;
    std::string candidate;
    std::map<std::string, std::string> fixture_sha256;
    std::vector<Frame> frames;
};

namespace detail {
inline void string(std::ostream& out, std::string_view value) {
    (void)research::utf8_length(value);
    constexpr char hex[] = "0123456789abcdef";
    out.put('"');
    for (unsigned char c : value) {
        if (c == '"' || c == '\\') { out.put('\\'); out.put(static_cast<char>(c)); }
        else if (c < 0x20) { out << "\\u00"; out.put(hex[c >> 4]); out.put(hex[c & 15]); }
        else out.put(static_cast<char>(c));
    }
    out.put('"');
}
inline void rect(std::ostream& out, Rect value) {
    // Decimal output is independent of stream locale/format flags.
    out << '[' << std::to_string(value.x) << ',' << std::to_string(value.y) << ','
        << std::to_string(value.width) << ',' << std::to_string(value.height) << ']';
}
inline void scalar(std::ostream& out, const Value& value) {
    std::visit([&](const auto& item) {
        using T = std::decay_t<decltype(item)>;
        if constexpr (std::is_same_v<T, std::monostate>) out << "null";
        else if constexpr (std::is_same_v<T, bool>) out << (item ? "true" : "false");
        else if constexpr (std::is_same_v<T, std::string>) string(out, item);
        else out << std::to_string(item);
    }, value);
}
template<class Range, class Write>
inline void array(std::ostream& out, const Range& values, Write write) {
    out << '[';
    bool first = true;
    for (const auto& item : values) {
        if (!first) out << ',';
        first = false;
        write(item);
    }
    out << ']';
}
inline void frame(std::ostream& out, const Frame& value) {
    out << "{\"workload\":"; string(out, value.workload);
    out << ",\"sequence\":" << std::to_string(value.sequence) << ",\"event\":"; string(out, value.event);
    out << ",\"viewport\":[" << std::to_string(value.width) << ',' << std::to_string(value.height) << "],\"nodes\":";
    array(out, value.nodes, [&](const Node& node) {
        out << "{\"id\":"; string(out, node.id);
        out << ",\"role\":"; string(out, node.role);
        out << ",\"bounds\":"; rect(out, node.bounds);
        out << ",\"text\":"; string(out, node.text);
        out << ",\"value\":"; scalar(out, node.value);
        out << ",\"enabled\":" << (node.enabled ? "true" : "false") << '}';
    });
    out << ",\"paint\":";
    array(out, value.paint, [&](const Paint& paint) {
        out << "{\"op\":"; string(out, paint.op);
        out << ",\"node\":"; string(out, paint.node);
        out << ",\"bounds\":"; rect(out, paint.bounds);
        out << ",\"color\":"; string(out, paint.color);
        out << ",\"text\":"; string(out, paint.text);
        out << '}';
    });
    out << '}';
}
} // namespace detail

inline void write_trace(std::ostream& out, const Trace& trace) {
    if (trace.kind == Kind::candidate_recording && trace.candidate.empty())
        throw std::invalid_argument("P2 candidate recording requires an identity");
    out << "{\"schema_version\":1,\"case_id\":"; detail::string(out, case_id);
    out << ",\"artifact_kind\":";
    detail::string(out, trace.kind == Kind::contract_reference ? "contract-reference" : "candidate-recording");
    out << ",\"candidate\":";
    if (trace.kind == Kind::contract_reference) out << "null";
    else detail::string(out, trace.candidate);
    out << ",\"fixture_sha256\":{";
    bool first = true;
    for (const auto& [path, hash] : trace.fixture_sha256) {
        if (!first) out << ',';
        first = false;
        detail::string(out, path); out << ':'; detail::string(out, hash);
    }
    out << "},\"frames\":";
    detail::array(out, trace.frames, [&](const Frame& frame) { detail::frame(out, frame); });
    out << "}\n";
    if (!out) throw std::runtime_error("P2 recording output failed");
}
} // namespace graphics_ui::prototype_contract
