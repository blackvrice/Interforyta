#include "layout.hpp"
#include <graphics-ui/research/fixtures.hpp>
#include <numeric>
#include <set>
#include <stdexcept>

namespace graphics_ui::flex_layout {
namespace {
void require(bool condition, const char* reason) {
    if (!condition) throw std::invalid_argument(reason);
}
int cap(std::int64_t value) { return static_cast<int>(std::clamp<std::int64_t>(value, 0, limit)); }
bool is_container(const Node& n) { return n.kind == Kind::row || n.kind == Kind::column || n.kind == Kind::grid; }
int resolve(Length length, int available, int fallback) {
    switch (length.unit) {
    case Unit::automatic: return fallback;
    case Unit::dip: return length.value;
    case Unit::percent: return available * length.value / 100;
    }
    throw std::logic_error("Unknown length unit");
}
int select(Axis axis, int available, bool exact, int natural) {
    const int preferred = resolve(axis.preferred, available, natural);
    return std::clamp(exact ? available : std::min(preferred, available), axis.min, axis.max);
}
int gap_total(int gap, std::size_t count) { return count ? gap * static_cast<int>(count - 1) : 0; }
int extent(Size size, bool horizontal) { return horizontal ? size.width : size.height; }
int extent(const Box& b, bool horizontal) { return horizontal ? b.width : b.height; }
Size oriented(int main, int cross, bool horizontal) { return horizontal ? Size{main, cross} : Size{cross, main}; }
Offer child_offer(int main, int cross, bool horizontal, bool exact_cross = false) {
    return {oriented(main, cross, horizontal), horizontal || exact_cross, !horizontal || exact_cross};
}
const Axis& axis(const Node& n, bool horizontal) { return horizontal ? n.width : n.height; }
int cross_offset(Align align, int free) {
    free = std::max(0, free);
    if (align == Align::end) return free;
    if (align == Align::center) return free / 2;
    return 0;
}
} // namespace

void validate(const Tree& root) {
    std::set<std::string> ids;
    auto length = [](Length value) {
        require(value.value >= 0 && value.value <= (value.unit == Unit::percent ? 100 : limit), "Invalid layout length");
    };
    auto visit = [&](auto&& self, const Tree& n, int depth) -> void {
        require(n && depth <= 16 && ids.size() < 4096, "Invalid layout tree size or depth");
        require(!n->id.empty() && n->id.size() <= 96 && ids.insert(n->id).second, "Invalid or duplicate layout ID");
        for (const auto& a : {n->width, n->height}) {
            require(0 <= a.min && a.min <= a.max && a.max <= limit, "Invalid layout min/max");
            length(a.preferred);
        }
        length(n->basis);
        require(0 <= n->grow && n->grow <= 64 && 0 <= n->shrink && n->shrink <= 64, "Invalid Flex weight");
        require(0 <= n->gap && n->gap <= 256 && 0 <= n->padding && n->padding <= 256, "Invalid layout spacing");
        require(1 <= n->columns && n->columns <= 64, "Invalid grid columns");
        require(is_container(*n) || n->children.empty(), "Leaf has children");
        (void)research::utf8_length(n->id);
        if (n->kind == Kind::text) {
            require(n->text.size() <= 4096 && !n->family.empty() && n->family.size() <= 128
                && n->family.find('\0') == std::string::npos && n->font_size >= 4 && n->font_size <= 128, "Invalid text style");
            (void)research::utf8_length(n->text);
            (void)research::utf8_length(n->family);
        }
        for (const auto& child : n->children) self(self, child, depth + 1);
    };
    visit(visit, root, 1);
}

std::vector<int> distribute(const std::vector<Track>& tracks, int space) {
    require(tracks.size() <= 4096 && space >= 0 && space <= limit, "Invalid Flex space");
    std::vector<int> values;
    for (const auto& t : tracks) {
        require(t.base >= 0 && t.base <= limit && t.min >= 0 && t.min <= t.max && t.max <= limit
            && t.grow >= 0 && t.grow <= 64 && t.shrink >= 0 && t.shrink <= 64, "Invalid Flex track");
        values.push_back(std::clamp(t.base, t.min, t.max));
    }
    const int delta = space - std::accumulate(values.begin(), values.end(), 0);
    if (!delta) return values;
    const bool growing = delta > 0;
    int remaining = growing ? delta : -delta;
    std::vector<int> capacity, weight;
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const auto& t = tracks[i];
        capacity.push_back(growing ? t.max - values[i] : values[i] - t.min);
        weight.push_back(capacity[i] == 0 ? 0 : growing ? t.grow : t.shrink * t.base);
    }
    auto move = [&](std::size_t i, int amount) { values[i] += growing ? amount : -amount; };
    while (remaining) {
        const auto total = std::accumulate(weight.begin(), weight.end(), std::int64_t{});
        if (!total) break;
        const auto budget = remaining;
        bool froze = false;
        for (std::size_t i = 0; i < tracks.size(); ++i) {
            if (!weight[i] || std::int64_t{budget} * weight[i] < std::int64_t{capacity[i]} * total) continue;
            move(i, capacity[i]);
            remaining -= capacity[i];
            weight[i] = 0;
            froze = true;
        }
        if (froze) continue;
        std::vector<std::pair<std::int64_t, std::size_t>> remainders;
        for (std::size_t i = 0; i < tracks.size(); ++i) {
            if (!weight[i]) continue;
            const auto product = std::int64_t{budget} * weight[i];
            const auto whole = static_cast<int>(product / total);
            move(i, whole);
            remaining -= whole;
            remainders.emplace_back(product % total, i);
        }
        std::stable_sort(remainders.begin(), remainders.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (int i = 0; i < remaining; ++i) move(remainders.at(i).second, 1);
        break;
    }
    return values;
}

Engine::Engine(std::shared_ptr<const Fonts> fonts, bool cached) : fonts_(std::move(fonts)), cached_(cached) {
    require(bool(fonts_), "Missing font provider");
}
void Engine::set_fonts(std::shared_ptr<const Fonts> fonts) {
    require(bool(fonts), "Missing font provider");
    fonts_ = std::move(fonts);
    clear();
}
TextMetrics Engine::text_metrics(const Node& n, int width, bool wrap) {
#ifdef GUI_FLEX_COUNTS
    ++counts_.font_calls;
#endif
    const auto m = fonts_->measure(n.text, n.family, n.font_size, width, wrap);
    require(m.width >= 0 && m.width <= limit && m.height >= 0 && m.height <= limit
        && m.baseline >= 0 && m.baseline <= m.height && m.min_width >= 0 && m.min_width <= limit && m.lines >= 0,
        "Font metrics outside supported range");
    return m;
}
Engine::Intrinsic Engine::intrinsic(const Tree& tree) {
    auto& entry = cache_[tree].intrinsic;
    if (entry) {
#ifdef GUI_FLEX_COUNTS
        ++counts_.intrinsic_hits;
#endif
        entry->used = pass_;
        return entry->value;
    }
    auto result = compute_intrinsic(tree);
    entry = Entry<Intrinsic>{result, pass_};
    return result;
}

Engine::Intrinsic Engine::compute_intrinsic(const Tree& tree) {
#ifdef GUI_FLEX_COUNTS
    ++counts_.intrinsic_misses;
#endif
    const auto& n = *tree;
    Intrinsic result{};
    Size natural{};
    if (n.kind == Kind::text) {
        result.text = text_metrics(n, limit, false);
        natural = {result.text.width, result.text.height};
    } else if (is_container(n)) {
        int main = 0, cross = 0, count = 0, grid_w = 0, grid_h = 0;
        const bool row = n.kind != Kind::column;
        for (const auto& child : n.children) if (child->visible) {
            const auto size = intrinsic(child).preferred;
            const auto& child_axis = axis(*child, row);
            // Percentages in the intrinsic pass are auto until the parent passes a finite offer.
            const int base = child->basis.unit == Unit::dip && n.kind != Kind::grid
                ? std::clamp(child->basis.value, child_axis.min, child_axis.max) : extent(size, row);
            main += base;
            cross = std::max(cross, extent(size, !row));
            if (n.kind == Kind::grid) {
                grid_w = std::max(grid_w, size.width);
                grid_h = std::max(grid_h, size.height);
            }
            ++count;
        }
        if (n.kind == Kind::grid && count) {
            const auto rows = (count + n.columns - 1) / n.columns;
            natural = {cap(std::int64_t{grid_w} * n.columns + gap_total(n.gap, n.columns)),
                       cap(std::int64_t{grid_h} * rows + gap_total(n.gap, rows))};
        } else {
            natural = oriented(cap(main + gap_total(n.gap, count)), cross, row);
        }
    }
    result.preferred = {
        std::clamp(n.width.preferred.unit == Unit::dip ? n.width.preferred.value : cap(natural.width + 2 * n.padding), n.width.min, n.width.max),
        std::clamp(n.height.preferred.unit == Unit::dip ? n.height.preferred.value : cap(natural.height + 2 * n.padding), n.height.min, n.height.max)};
    return result;
}

std::shared_ptr<const Geometry> Engine::arrange(const Tree& tree, Offer offer) {
    if (++work_ > 250000) throw std::runtime_error("Layout work budget exceeded");
    auto& offers = cache_[tree].offers;
    if (auto found = offers.find(offer); found != offers.end()) {
#ifdef GUI_FLEX_COUNTS
        ++counts_.layout_hits;
#endif
        found->second.used = pass_;
        return found->second.value;
    }
    auto result = compute(tree, offer);
    offers.emplace(offer, Entry<std::shared_ptr<const Geometry>>{result, pass_});
    return result;
}

std::shared_ptr<const Geometry> Engine::compute(const Tree& tree, Offer offer) {
#ifdef GUI_FLEX_COUNTS
    ++counts_.layout_misses;
#endif
    const auto& n = *tree;
    auto layout = std::make_shared<Geometry>();
    auto& b = layout->box;
    b.id = n.id;
    const auto preferred = intrinsic(tree);
    b.width = select(n.width, offer.size.width, offer.exact_width, preferred.preferred.width);
    b.height = select(n.height, offer.size.height, offer.exact_height, preferred.preferred.height);
    const int inset = 2 * n.padding;
    if (n.kind == Kind::text) {
        const int text_width = std::max(0, b.width - inset);
        const auto text = n.text_wrap && text_width < preferred.text.width ? text_metrics(n, text_width, true) : preferred.text;
        b.height = select(n.height, offer.size.height, offer.exact_height, cap(text.height + inset));
        b.baseline = std::min(b.height, n.padding + text.baseline);
        b.overflow_x = std::max(0, text.width + inset - b.width);
        b.overflow_y = std::max(0, text.height + inset - b.height);
        return layout;
    }
    if (n.kind == Kind::box) {
        b.baseline = b.height;
        return layout;
    }

    const bool horizontal = n.kind != Kind::column;
    const bool grid = n.kind == Kind::grid;
    int main = std::max(0, (horizontal ? b.width : b.height) - inset);
    const auto& cross_axis = axis(n, !horizontal);
    const bool exact_cross = horizontal ? offer.exact_height : offer.exact_width;
    const bool auto_cross = !exact_cross && cross_axis.preferred.unit == Unit::automatic;
    const int offered_cross = extent(offer.size, !horizontal);
    const int available_cross = std::max(0, (auto_cross ? std::clamp(offered_cross, cross_axis.min, cross_axis.max)
                                                       : (horizontal ? b.height : b.width)) - inset);

    std::vector<Tree> children;
    for (const auto& child : n.children) if (child->visible) children.push_back(child);
    std::vector<Track> tracks;
    const bool auto_column = !horizontal && !offer.exact_height && n.height.preferred.unit == Unit::automatic;
    std::vector<int> column_natural;
    if (!horizontal) {
        int natural_height = inset + gap_total(n.gap, children.size());
        for (const auto& child : children) {
            int preferred_height = intrinsic(child).preferred.height;
            if (child->basis.unit == Unit::automatic && child->height.preferred.unit == Unit::automatic && child->kind != Kind::box) {
                const bool stretch = !auto_cross && child->align_self.value_or(n.align) == Align::stretch
                    && child->width.preferred.unit == Unit::automatic;
                // A block's natural height depends on the width assigned for text and descendants.
                const int height_cap = std::max(0, std::min(offer.size.height, n.height.max) - inset);
                preferred_height = arrange(child, {{available_cross, height_cap}, stretch, false})->box.height;
            }
            column_natural.push_back(preferred_height);
            natural_height += std::clamp(resolve(child->basis, main, preferred_height), child->height.min, child->height.max);
        }
        if (auto_column) {
            b.height = select(n.height, offer.size.height, false, cap(natural_height));
            main = std::max(0, b.height - inset);
        }
    }
    if (!grid) for (const auto& child : children) {
        const auto& a = axis(*child, horizontal);
        const int natural = horizontal ? intrinsic(child).preferred.width : column_natural.at(tracks.size());
        const int basis = resolve(child->basis, main, resolve(a.preferred, main, natural));
        tracks.push_back({basis, a.min, a.max, child->grow, child->shrink});
    }
    std::vector<std::pair<std::size_t, std::size_t>> lines;
    for (std::size_t start = 0; start < children.size();) {
        std::size_t end = children.size();
        if (grid) end = std::min(end, start + n.columns);
        else if (n.wrap) {
            end = start + 1;
            auto basis = [&](std::size_t i) { return std::clamp(tracks[i].base, tracks[i].min, tracks[i].max); };
            int span = basis(start);
            while (end < children.size() && span + n.gap + basis(end) <= main) span += n.gap + basis(end++);
        }
        lines.emplace_back(start, end);
        start = end;
    }

    int cross_cursor = 0;
    int content_main = 0, content_cross = 0;
    for (auto [start, end] : lines) {
        const int count = static_cast<int>(end - start);
        std::vector<int> allocations;
        if (grid) {
            const int free = std::max(0, main - gap_total(n.gap, n.columns));
            for (int i = 0; i < count; ++i) allocations.push_back(free / n.columns + (i < free % n.columns));
        } else {
            allocations = distribute({tracks.begin() + start, tracks.begin() + end}, std::max(0, main - gap_total(n.gap, count)));
        }

        struct Item { std::shared_ptr<const Geometry> result; Align align; };
        std::vector<Item> line;
        int line_cross = (!grid && lines.size() == 1 && !auto_cross) ? available_cross : 0;
        int ascent = 0, descent = 0;
        for (std::size_t i = start; i < end; ++i) {
            const auto& child = children[i];
            const auto align = child->align_self.value_or(n.align);
            const bool can_stretch = align == Align::stretch && axis(*child, !horizontal).preferred.unit == Unit::automatic;
            const bool stretch = can_stretch && !grid && lines.size() == 1 && !auto_cross;
            auto result = arrange(child, child_offer(allocations[i - start], available_cross, horizontal, stretch));
            const int size = extent(result->box, !horizontal);
            if (horizontal && align == Align::baseline) {
                ascent = std::max(ascent, result->box.baseline);
                descent = std::max(descent, size - result->box.baseline);
            }
            line_cross = std::max(line_cross, size);
            line.push_back({std::move(result), align == Align::stretch && !can_stretch ? Align::start : align});
        }
        line_cross = std::max(line_cross, ascent + descent);
        for (int i = 0; i < count; ++i) {
            auto& child = line[i];
            if (child.align == Align::stretch && extent(child.result->box, !horizontal) != line_cross) {
                child.result = arrange(children[start + i], child_offer(allocations[i], cap(line_cross), horizontal, true));
            }
        }

        const int gap = gap_total(n.gap, count);
        int occupied = gap;
        for (const auto& item : line) occupied += extent(item.result->box, horizontal);
        const int free = grid ? 0 : std::max(0, main - occupied);
        int cursor = n.justify == Justify::end ? free : n.justify == Justify::center ? free / 2 : 0;
        for (int i = 0; i < count; ++i) {
            auto& item = line[i];
            const auto& box = item.result->box;
            const int cross = horizontal && item.align == Align::baseline ? ascent - box.baseline
                : cross_offset(item.align, line_cross - extent(box, !horizontal));
            const auto position = oriented(n.padding + cursor, n.padding + cross_cursor + cross, horizontal);
            layout->children.push_back({position.width, position.height, item.result});
            const auto main_overflow = horizontal ? box.overflow_x : box.overflow_y;
            const auto cross_overflow = horizontal ? box.overflow_y : box.overflow_x;
            content_main = std::max(content_main, cursor + extent(box, horizontal) + main_overflow);
            content_cross = std::max(content_cross, cross_cursor + cross + extent(box, !horizontal) + cross_overflow);
            cursor += (grid ? allocations[i] : extent(box, horizontal)) + n.gap;
            if (n.justify == Justify::space_between && count > 1 && i + 1 < count)
                cursor += free / (count - 1) + (i < free % (count - 1));
        }
        cross_cursor += line_cross;
        if (end < children.size()) cross_cursor += n.gap;
    }
    if (auto_cross) {
        const int size = select(cross_axis, offered_cross, false, cap(cross_cursor + inset));
        (horizontal ? b.height : b.width) = size;
    }
    b.baseline = b.height;
    const auto content = oriented(content_main + inset, std::max(content_cross, cross_cursor) + inset, horizontal);
    b.overflow_x = std::max(0, content.width - b.width);
    b.overflow_y = std::max(0, content.height - b.height);
    return layout;
}

void Engine::prune() {
    for (auto it = cache_.begin(); it != cache_.end();) {
        std::size_t removed = 0;
        auto& entry = it->second;
        if (it->first.expired()) {
            removed = entry.offers.size() + entry.intrinsic.has_value();
            it = cache_.erase(it);
        } else {
            // Retain descendants across root hits. Bound retained offers, including across resize.
            while (entry.offers.size() > 2) {
                const auto oldest = std::min_element(entry.offers.begin(), entry.offers.end(), [](const auto& a, const auto& b) {
                    return a.second.used < b.second.used;
                });
                entry.offers.erase(oldest);
                ++removed;
            }
            ++it;
        }
#ifdef GUI_FLEX_COUNTS
        counts_.evictions += static_cast<unsigned>(removed);
#else
        (void)removed;
#endif
    }
    // Callers can keep past source roots alive. Limit their collective cache footprint.
    if (cache_.size() > 8192) {
#ifdef GUI_FLEX_COUNTS
        counts_.evictions += static_cast<unsigned>(entries());
#endif
        clear();
    }
}
std::size_t Engine::entries() const {
    std::size_t result = 0;
    for (const auto& [tree, entry] : cache_) {
        (void)tree;
        result += entry.offers.size() + entry.intrinsic.has_value();
    }
    return result;
}
std::shared_ptr<const Geometry> Engine::solve(const Tree& root, Offer offer) {
    require(root && offer.size.width >= 0 && offer.size.width <= limit && offer.size.height >= 0 && offer.size.height <= limit, "Invalid layout offer");
    ++pass_;
    counts_ = {};
    work_ = 0;
    try {
        auto result = root->visible ? arrange(root, offer) : nullptr;
        if (cached_) prune();
        else clear();
        return result;
    } catch (...) {
        clear();
        throw;
    }
}

std::vector<Box> record(const std::shared_ptr<const Geometry>& layout) {
    std::vector<Box> output;
    auto visit = [&](auto&& self, const Geometry& g, int x, int y) -> void {
        auto box = g.box;
        box.x = x;
        box.y = y;
        output.push_back(std::move(box));
        for (const auto& p : g.children) self(self, *p.child, x + p.x, y + p.y);
    };
    if (layout) visit(visit, *layout, 0, 0);
    return output;
}
} // namespace graphics_ui::flex_layout
