#pragma once
#include "recording.hpp"
#include "nested_state_input.hpp"
#include <sstream>

// Observation DTO/writer only. No reconciliation, binding, ownership or layout algorithm.
namespace graphics_ui::nested_observation {
namespace pc = prototype_contract;
using Path = nested_input::Path;
struct Cell { Path path; std::int64_t count{}, generation{}; bool visible{}; };
struct Journal { std::string kind; Path path; std::int64_t generation{}, initial{}; };
struct Result { std::string op, status = "committed"; std::vector<Journal> journal; };
struct Owner {
    std::int64_t token{}, revision{}, created{}, released{};
    std::string slot; bool alive{};
    std::vector<nested_input::Node> tree;
    std::vector<Cell> cells;
};
struct Slot { std::string slot, status = "vacant"; std::int64_t token{}; };
inline void path(std::ostream& out, const Path& p) {
    pc::detail::array(out, p, [&](const auto& s) {
        out << "{\"type\":"; pc::detail::string(out,s.type); out << ",\"key\":"; pc::detail::string(out,s.key); out << '}';
    });
}
inline void tree(std::ostream& out, const std::vector<nested_input::Node>& roots) {
    pc::detail::array(out, roots, [&](const auto& node) {
        out << "{\"type\":"; pc::detail::string(out,node.type); out << ",\"key\":"; pc::detail::string(out,node.key);
        out << ",\"title\":"; pc::detail::string(out,node.title); out << ",\"initial\":" << node.initial
            << ",\"present\":" << (node.present?"true":"false") << ",\"visible\":" << (node.visible?"true":"false") << ",\"children\":";
        tree(out,node.children); out << '}';
    });
}
inline void owner(std::ostream& out, const Owner& o) {
    out << "{\"token\":" << o.token << ",\"slot\":"; pc::detail::string(out,o.slot);
    out << ",\"alive\":" << (o.alive?"true":"false") << ",\"revision\":" << o.revision << ",\"tree\":"; tree(out,o.tree);
    out << ",\"cells\":"; pc::detail::array(out,o.cells,[&](const auto& c) {
        out << "{\"path\":"; path(out,c.path); out << ",\"count\":" << c.count << ",\"generation\":" << c.generation
            << ",\"visible\":" << (c.visible?"true":"false") << '}';
    });
    out << ",\"created\":" << o.created << ",\"released\":" << o.released << ",\"live\":" << o.cells.size() << '}';
}
inline void result(std::ostream& out, const Result& r) {
    out << "{\"op\":"; pc::detail::string(out,r.op); out << ",\"status\":"; pc::detail::string(out,r.status); out << ",\"journal\":";
    pc::detail::array(out,r.journal,[&](const auto& j) {
        out << "{\"kind\":"; pc::detail::string(out,j.kind); out << ",\"path\":"; path(out,j.path); out << ",\"generation\":" << j.generation;
        if (j.kind=="mount") out << ",\"initial\":" << j.initial;
        out << '}';
    }); out << '}';
}
inline std::string bytes(const Owner& o) { std::ostringstream out; owner(out,o); return out.str(); }
inline std::string bytes(const pc::Frame& f) { std::ostringstream out; pc::detail::frame(out,f); return out.str(); }
} // namespace graphics_ui::nested_observation
