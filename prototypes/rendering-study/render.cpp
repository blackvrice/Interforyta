#include "render.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <set>
#include <stdexcept>
#include <unordered_map>

namespace graphics_ui::rendering_study {
namespace {
#ifdef GUI_RENDER_STUDY_COUNTS
inline constexpr bool instrumented = true;
#else
inline constexpr bool instrumented = false;
#endif
using Clock = std::chrono::steady_clock;
double elapsed(Clock::time_point begin) { return std::chrono::duration<double, std::micro>(Clock::now() - begin).count(); }
void require(bool valid, const char* reason) {
    if (!valid) throw std::invalid_argument(reason);
}

Rect intersect(Rect a, Rect b) {
    const int x = std::max(a.x, b.x);
    const int y = std::max(a.y, b.y);
    return {x, y, std::max(0, std::min(a.x + a.w, b.x + b.w) - x), std::max(0, std::min(a.y + a.h, b.y + b.h) - y)};
}
Rect shift(Rect rect, int x, int y) { return {rect.x + x, rect.y + y, rect.w, rect.h}; }
Rect coverage(const Draw& draw) { return intersect(draw.brush.rect, draw.clip); }

template<class Context>
Context entering(const Node& n, Context inherited) {
    inherited.x += n.x;
    inherited.y += n.y;
    if (n.clip) inherited.clip = intersect(inherited.clip, shift(*n.clip, inherited.x, inherited.y));
    return inherited;
}
template<class Context>
std::optional<Draw> resolved_draw(const Node& n, Context current) {
    if (!n.brush || (n.brush->color >> 24) == 0) return {};
    Draw draw{n.id, *n.brush, current.clip};
    draw.brush.rect = shift(draw.brush.rect, current.x, current.y);
    if (coverage(draw).empty()) return {};
    return draw;
}
template<class Context, class Emit>
void walk(const Tree& tree, Context inherited, Counters& counts, const Emit& emit) {
    if constexpr (instrumented) ++counts.visited;
    if (!tree->visible) return;
    const auto current = entering(*tree, inherited);
    if (current.clip.empty()) return;
    if (auto draw = resolved_draw(*tree, current)) emit(*draw);
    for (const auto& child : tree->children) walk(child, current, counts, emit);
}

struct Damage {
    std::vector<Rect> regions;
    unsigned tiles{};
    bool full{};
};
inline constexpr int tile = 8;
Damage full_damage(Rect viewport) {
    return {{viewport}, static_cast<unsigned>(((viewport.w + tile - 1) / tile) * ((viewport.h + tile - 1) / tile)), true};
}

Damage changed_regions(const std::vector<Draw>& before, const std::vector<Draw>& after, Rect viewport) {
    const int columns = (viewport.w + tile - 1) / tile;
    const int rows = (viewport.h + tile - 1) / tile;
    std::vector<unsigned char> mask(columns * rows);
    auto mark = [&](const Draw& draw) {
        const auto r = coverage(draw);
        if (r.empty()) return;
        for (int y = r.y / tile; y <= (r.y + r.h - 1) / tile; ++y)
            for (int x = r.x / tile; x <= (r.x + r.w - 1) / tile; ++x)
                mask[y * columns + x] = 1;
    };
    std::unordered_map<std::string_view, const Draw*> old_items, new_items;
    old_items.reserve(before.size());
    new_items.reserve(after.size());
    for (const auto& item : before) old_items.emplace(item.id, &item);
    for (const auto& item : after) new_items.emplace(item.id, &item);
    std::vector<const Draw*> old_common, new_common;
    for (const auto& item : before) {
        const auto found = new_items.find(item.id);
        if (found == new_items.end()) mark(item);
        else {
            old_common.push_back(&item);
            if (item != *found->second) { mark(item); mark(*found->second); }
        }
    }
    for (const auto& item : after) {
        if (old_items.contains(item.id)) new_common.push_back(&item);
        else mark(item);
    }
    std::size_t first = 0, last = old_common.size();
    while (first < last && old_common[first]->id == new_common[first]->id) ++first;
    while (last > first && old_common[last - 1]->id == new_common[last - 1]->id) --last;
    for (std::size_t i = first; i < last; ++i) { mark(*old_common[i]); mark(*new_common[i]); }

    const auto count = static_cast<unsigned>(std::count(mask.begin(), mask.end(), static_cast<unsigned char>(1)));
    if (count * 2 > mask.size()) return full_damage(viewport);
    Damage result{{}, count, false};
    for (int y = 0; y < rows; ++y) for (int x = 0; x < columns;) {
        if (!mask[y * columns + x]) { ++x; continue; }
        const int start = x++;
        while (x < columns && mask[y * columns + x]) ++x;
        result.regions.push_back(intersect(viewport, {start * tile, y * tile, (x - start) * tile, tile}));
    }
    return result;
}

struct InjectedFailure {};
struct Backup {
    Rect rect;
    std::vector<Pixel> pixels;
};

std::vector<Backup> capture(const Surface& target, const Damage& damage) {
    std::vector<Backup> result;
    result.reserve(damage.regions.size());
    for (const Rect r : damage.regions) {
        Backup copy{r, {}};
        copy.pixels.reserve(r.w * r.h);
        for (int y = r.y; y < r.y + r.h; ++y) {
            const auto begin = target.pixels.begin() + y * target.width + r.x;
            copy.pixels.insert(copy.pixels.end(), begin, begin + r.w);
        }
        result.push_back(std::move(copy));
    }
    return result;
}
void restore(Surface& target, const std::vector<Backup>& saved, Counters& counts) noexcept {
    for (const auto& copy : saved) {
        const auto r = copy.rect;
        for (int y = 0; y < r.h; ++y)
            std::copy_n(copy.pixels.begin() + y * r.w, r.w, target.pixels.begin() + (y + r.y) * target.width + r.x);
        if constexpr (instrumented) counts.restored_pixels += r.w * r.h;
    }
}
void clear(Surface& target, Rect r) {
    for (int y = r.y; y < r.y + r.h; ++y)
        std::fill_n(target.pixels.begin() + y * target.width + r.x, r.w, background);
}

Pixel pixel(Brush brush, int x, int y, Pixel dest) {
    const unsigned alpha = brush.color >> 24;
    if (brush.texture == 0 && alpha == 255) return brush.color;
    const auto local_x = x - brush.rect.x;
    const auto local_y = y - brush.rect.y;
    const auto shade = (brush.texture == 1 && ((local_x / 3 + local_y / 3) & 1)) ? 120u
        : (brush.texture == 2 && ((local_x + local_y * 2) % 7 < 3)) ? 180u : 255u;
    Pixel result = 0xff000000u;
    for (int channel : {0, 8, 16}) {
        const auto source = (((brush.color >> channel) & 255u) * shade + 127) / 255;
        const auto target = (dest >> channel) & 255u;
        result |= ((source * alpha + target * (255 - alpha) + 127) / 255) << channel;
    }
    return result;
}

class Batcher {
    Surface& target_;
    const Damage& damage_;
    Counters& counts_;
    bool fail_;
    bool painted_{};
    struct Instance { Brush brush; Rect clipped; };
    std::array<Instance, 64> batch_;
    std::size_t size_{};
    Rect clip_;
    unsigned texture_{};

    bool relevant(Rect bounds) const {
        return damage_.full || std::any_of(damage_.regions.begin(), damage_.regions.end(),
            [&](Rect region) { return !intersect(region, bounds).empty(); });
    }
    void flush() {
        if (!size_) return;
        if constexpr (instrumented) ++counts_.batches;
        for (std::size_t i = 0; i < size_; ++i) {
            const auto& instance = batch_[i];
            if constexpr (instrumented) ++counts_.draws;
            for (Rect region : damage_.regions) {
                const auto r = intersect(instance.clipped, region);
                if (r.empty()) continue;
                if constexpr (instrumented) {
                    ++counts_.fragments;
                    counts_.painted_pixels += r.w * r.h;
                }
                for (int y = r.y; y < r.y + r.h; ++y) {
                    auto* dest = target_.pixels.data() + y * target_.width + r.x;
                    if (!instance.brush.texture && instance.brush.color >> 24 == 255) {
                        std::fill_n(dest, r.w, instance.brush.color);
                    } else {
                        for (int offset = 0; offset < r.w; ++offset)
                            dest[offset] = pixel(instance.brush, r.x + offset, y, dest[offset]);
                    }
                }
                painted_ = true;
            }
            if (fail_ && painted_) throw InjectedFailure{};
        }
        size_ = 0;
    }
public:
    Batcher(Surface& target, const Damage& damage, Counters& counts, bool fail)
        : target_(target), damage_(damage), counts_(counts), fail_(fail) {}
    void add(const Draw& draw) {
        const auto bounds = coverage(draw);
        if (!relevant(bounds)) return;
        if (size_ && (size_ == batch_.size() || clip_ != draw.clip || texture_ != draw.brush.texture)) flush();
        clip_ = draw.clip;
        texture_ = draw.brush.texture;
        batch_[size_++] = {draw.brush, bounds};
    }
    void finish() {
        flush();
        if (fail_ && !painted_) throw InjectedFailure{};
    }
};
} // namespace

void validate(const Tree& tree, int width, int height) {
    require(width > 0 && height > 0 && width <= 2048 && height <= 2048, "Invalid framebuffer size");
    std::set<std::string_view> ids;
    const auto coordinate = [](int value) { return value >= -4096 && value <= 4096; };
    const auto rectangle = [&](Rect r) { return coordinate(r.x) && coordinate(r.y) && r.w >= 0 && r.w <= 4096 && r.h >= 0 && r.h <= 4096; };
    auto visit = [&](auto&& self, const Tree& n, int depth) -> void {
        require(n && depth <= 16 && ids.size() < 4096, "Invalid scene tree size");
        require(!n->id.empty() && n->id.size() <= 96 && ids.insert(n->id).second, "Empty or duplicate scene ID");
        require(coordinate(n->x) && coordinate(n->y), "Invalid translation");
        require(!n->clip || rectangle(*n->clip), "Invalid clip");
        require(!n->brush || (rectangle(n->brush->rect) && n->brush->texture < 3), "Invalid brush");
        for (const auto& child : n->children) self(self, child, depth + 1);
    };
    visit(visit, tree, 1);
}

struct Renderer::Resolved {
    std::optional<Draw> draw;
    std::vector<Graph> children;
};

Renderer::Graph Renderer::resolve(const Tree& tree, Context inherited, Counters& counts) {
    if (const auto found = cache_.find(tree); found != cache_.end() && found->second.inherited == inherited) {
        if constexpr (instrumented) ++counts.reused;
        return found->second.graph;
    }
    if constexpr (instrumented) ++counts.visited;
    const auto current = entering(*tree, inherited);
    auto result = std::make_shared<Resolved>();
    if (tree->visible && !current.clip.empty()) {
        result->draw = resolved_draw(*tree, current);
        result->children.reserve(tree->children.size());
        for (const auto& child : tree->children) result->children.push_back(resolve(child, current, counts));
    }
    cache_.insert_or_assign(tree, Entry{inherited, result});
    return result;
}

Observation Renderer::render(const Tree& tree, int width, int height, bool fail_after_draw) {
    Observation result;
    auto start = Clock::now();
    try {
        validate(tree, width, height);
    } catch (const std::invalid_argument&) {
        result.validate_us = elapsed(start);
        return result;
    }
    result.validate_us = elapsed(start);
    start = Clock::now();
    const Rect viewport{0, 0, width, height};
    const Context context{0, 0, viewport};
    const bool retained = mode_ == Mode::retained || mode_ == Mode::dirty;
    const bool dirty = mode_ == Mode::dirty;
    Graph graph;
    SharedList commands;
    if (retained) graph = resolve(tree, context, result.counts);
    if (graph && graph == last_graph_) {
        commands = last_commands_;
    } else if (mode_ != Mode::immediate) {
        auto list = std::make_shared<List>();
        auto emit = [&](const Draw& draw) { list->push_back(draw); };
        if (graph) {
            auto flatten = [&](auto&& self, const Resolved& n) -> void {
                if (n.draw) emit(*n.draw);
                for (const auto& child : n.children) self(self, *child);
            };
            flatten(flatten, *graph);
        } else {
            walk(tree, context, result.counts, emit);
        }
        commands = std::move(list);
    }
    const bool same_size = surface_.width == width && surface_.height == height;
    Damage damage;
    if (!dirty || !same_size) damage = full_damage(viewport);
    else if (commands != last_commands_) damage = changed_regions(*last_commands_, *commands, viewport);
    if constexpr (instrumented) result.counts.dirty_tiles = damage.tiles;
    result.prepare_us = elapsed(start);

    start = Clock::now();
    Surface staged;
    Surface* target = &surface_;
    if (damage.full) {
        staged = {width, height, std::vector<Pixel>(width * height, background)};
        target = &staged;
    }
    const auto saved = damage.full ? std::vector<Backup>{} : capture(*target, damage);
    if (!damage.full) for (Rect r : damage.regions) clear(*target, r);
    try {
        if (!damage.regions.empty() || fail_after_draw) {
            Batcher batch(*target, damage, result.counts, fail_after_draw);
            if (mode_ == Mode::immediate) walk(tree, context, result.counts, [&](const Draw& draw) { batch.add(draw); });
            else for (const auto& draw : *commands) batch.add(draw);
            batch.finish();
        }
    } catch (const InjectedFailure&) {
        restore(*target, saved, result.counts);
        result.rolled_back = true;
        result.execute_us = elapsed(start);
        return result;
    } catch (...) {
        restore(*target, saved, result.counts);
        throw;
    }
    result.execute_us = elapsed(start);

    start = Clock::now();
    if (damage.full) surface_ = std::move(staged);
    if (retained) {
        last_graph_ = std::move(graph);
        last_commands_ = std::move(commands);
        std::erase_if(cache_, [](const auto& entry) { return entry.first.expired(); });
        if (cache_.size() > 8192) cache_.clear();
    }
    result.submitted = true;
    result.publish_us = elapsed(start);
    return result;
}
} // namespace graphics_ui::rendering_study
