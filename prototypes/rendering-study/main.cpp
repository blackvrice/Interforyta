#include "render.hpp"
#include "recording.hpp"
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace render = graphics_ui::rendering_study;
namespace wire = graphics_ui::prototype_contract::detail;
using namespace render;
using Clock = std::chrono::steady_clock;
#ifdef GUI_RENDER_STUDY_COUNTS
inline constexpr bool instrumented = true;
#else
inline constexpr bool instrumented = false;
#endif

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

Tree shape(std::string id, Rect rect, Pixel color, unsigned texture = 0) {
    Node n;
    n.id = std::move(id);
    n.brush = Brush{rect, color, texture};
    return node(std::move(n));
}
Node group(std::string id, int x, int y, std::vector<Tree> children, std::optional<Rect> clip = {}) {
    Node n;
    n.id = std::move(id);
    n.x = x;
    n.y = y;
    n.clip = clip;
    n.children = std::move(children);
    return n;
}

Tree small_scene() {
    auto card = group("card0", 3, 3, {
        shape("card0.body", {-2, 0, 23, 17}, 0xd0df7a21, 1),
        node(group("nested", 4, 2, {shape("card0.badge", {-2, -1, 21, 12}, 0x976619e0, 2)}, Rect{1, 0, 15, 9}))
    }, Rect{0, 0, 24, 18});
    auto overlay = group("card1", 13, 8, {
        shape("card1.body", {0, 0, 26, 20}, 0x8541d58c),
        shape("card1.badge", {5, 2, 7, 14}, 0xff34aefa)
    }, Rect{0, 0, 20, 18});
    return node(group("root", 0, 0, {node(card), node(overlay),
        shape("tail", {42, 27, 15, 13}, 0xff80603a),
        shape("outside", {-24, -11, 6, 5}, 0xffffeeee)
    }, Rect{1, 1, 50, 37}));
}

Tree card(int index) {
    const auto id = "card" + std::to_string(index);
    const int x = index == 1 ? 12 : (index * 37) % 294;
    const int y = index == 1 ? 7 : (index * 17) % 167;
    return node(group(id, x, y, {
        shape(id + ".body", {-2, 0, 25, 18}, 0xa04396b5u + static_cast<Pixel>((index % 16) * 0x10101), 1),
        shape(id + ".badge", {4, 4, 13, 10}, 0xaf60b02c, index % 3 == 0 ? 2u : 1u)
    }, Rect{0, 0, 22, 16}));
}
Tree workload(int size) {
    if (!size) return small_scene();
    auto root = group("root", 0, 0, {});
    for (int i = 0; i < size; ++i) root.children.push_back(card(i));
    return node(std::move(root));
}

inline constexpr std::string_view events[] = {
    "initial", "idle", "color", "move", "hide", "show", "clip", "texture", "reorder",
    "remove", "reinsert", "resize", "reject_input", "reject_submit", "retry", "idle_after_retry"
};

Tree change(const Tree& root, std::string_view event, bool small, int& width, int& height) {
    if (event == "color") return edit(root, "card0.body", [](Node& n) { n.brush->color = 0xf02364f1; });
    if (event == "move") return edit(root, "card0", [](Node& n) { n.x += 7; n.y += 3; });
    if (event == "hide" || event == "show") return edit(root, "card1", [&](Node& n) { n.visible = event == "show"; });
    if (event == "clip") return edit(root, "card0", [](Node& n) { n.clip = Rect{4, 1, 15, 12}; });
    if (event == "texture") return edit(root, "card0.badge", [](Node& n) { n.brush->texture = 0; });
    if (event == "reorder") return edit(root, "root", [](Node& n) { std::swap(n.children[0], n.children[1]); });
    if (event == "remove") return edit(root, "root", [](Node& n) { n.children.erase(n.children.begin() + 1); });
    if (event == "reinsert") return edit(root, "root", [small](Node& n) {
        auto replacement = small ? small_scene()->children.front() : card(0);
        replacement = edit(replacement, "card0.body", [](Node& body) { body.brush->color = 0xeb303df3; });
        n.children.insert(n.children.begin() + 1, std::move(replacement));
    });
    if (event == "resize") {
        width = small ? 41 : 221;
        height = small ? 29 : 147;
    }
    if (event == "reject_input") return edit(root, "card0.badge", [](Node& n) { n.brush->texture = 7; });
    if (event == "reject_submit" || event == "retry")
        return edit(root, "card0.body", [](Node& n) { n.brush->color = 0xb023acdd; });
    return root;
}

void rect(Rect r) { std::cout << '[' << r.x << ',' << r.y << ',' << r.w << ',' << r.h << ']'; }
void scene(const Tree& root) {
    std::cout << "{\"id\":";
    wire::string(std::cout, root->id);
    std::cout << ",\"offset\":[" << root->x << ',' << root->y << "],\"visible\":" << (root->visible ? "true" : "false") << ",\"clip\":";
    if (root->clip) rect(*root->clip);
    else std::cout << "null";
    std::cout << ",\"brush\":";
    if (root->brush) {
        std::cout << "{\"rect\":";
        rect(root->brush->rect);
        std::cout << ",\"color\":" << root->brush->color << ",\"texture\":" << root->brush->texture << '}';
    } else std::cout << "null";
    std::cout << ",\"children\":";
    wire::array(std::cout, root->children, [](const Tree& child) { scene(child); });
    std::cout << '}';
}
std::string pixels_hex(const Surface& surface) {
    constexpr char digits[] = "0123456789abcdef";
    std::string output;
    output.reserve(surface.pixels.size() * 8);
    for (const auto value : surface.pixels) for (int shift = 0; shift != 32; shift += 8) {
        const auto byte = (value >> shift) & 255;
        output += digits[byte >> 4];
        output += digits[byte & 15];
    }
    return output;
}
std::uint64_t fingerprint(const Surface& surface) {
    std::uint64_t hash = 14695981039346656037ull;
    auto add = [&](std::uint32_t value) {
        for (int shift = 0; shift != 32; shift += 8) hash = (hash ^ ((value >> shift) & 255)) * 1099511628211ull;
    };
    add(surface.width);
    add(surface.height);
    for (const auto value : surface.pixels) add(value);
    return hash;
}
void emit_counts(Counters c) {
    if constexpr (instrumented) {
        std::cout << '[' << c.visited << ',' << c.reused << ',' << c.draws << ',' << c.batches << ',' << c.fragments
                  << ',' << c.dirty_tiles << ',' << c.painted_pixels << ',' << c.restored_pixels << ']';
    } else std::cout << "null";
}

void batch_gate(Mode mode) {
    Node root = group("root", 0, 0, {});
    for (int i = 0; i < 70; ++i) root.children.push_back(shape("shape" + std::to_string(i), {1, 1, 4, 3}, 0xe01e47dc));
    Renderer renderer(mode);
    const auto same = renderer.render(node(root), 12, 9);
    root.children[30] = edit(root.children[30], "shape30", [](Node& n) { n.brush->texture = 1; });
    root.children[50] = edit(root.children[50], "shape50", [](Node& n) { n.clip = Rect{2, 1, 3, 3}; });
    const auto split = renderer.render(node(root), 12, 9);
    require(same.submitted && split.submitted, "Batch gate failed");
    if constexpr (instrumented)
        require(same.counts.draws == 70 && same.counts.batches == 2 && split.counts.draws == 70 && split.counts.batches == 5, "Batch length, material or clip boundary differs");
    std::cout << '[';
    emit_counts(same.counts);
    std::cout << ',';
    emit_counts(split.counts);
    std::cout << ']';
}

void run(Mode mode, std::string_view name, int size, bool check) {
    const bool small = size == 0;
    std::cout << "{\"case\":\"p2-09-rendering-structure\",\"mode\":";
    wire::string(std::cout, name);
    std::cout << ",\"size\":" << size << ",\"instrumented\":" << (instrumented ? "true" : "false") << ',';
    if (small) {
        std::cout << "\"batch_gate\":";
        batch_gate(mode);
        std::cout << ',';
    }
    std::cout << "\"cycles\":[";
    for (int i = 0; i < (check ? 1 : 8); ++i) {
        if (i) std::cout << ',';
        std::cout << "{\"warmup\":" << (!check && i < 2 ? "true" : "false") << ",\"events\":[";
        auto root = workload(size);
        Renderer renderer(mode);
        int width = small ? 53 : 320, height = small ? 39 : 192;
        std::uint64_t prior_frame{};
        unsigned index{};
        for (auto event : events) {
            if (index++) std::cout << ',';
            int next_width = width, next_height = height;
            const auto edit_start = Clock::now();
            const auto staged = change(root, event, small, next_width, next_height);
            const auto edit_us = std::chrono::duration<double, std::micro>(Clock::now() - edit_start).count();
            require(bool(staged), "Scene edit did not resolve an ID");
            const auto result = renderer.render(staged, next_width, next_height, event == "reject_submit");
            const bool valid = event != "reject_input" && event != "reject_submit";
            require(result.submitted == valid && result.rolled_back == (event == "reject_submit"), "Invalid commit or rollback state");
            if (result.submitted) {
                root = staged;
                width = next_width;
                height = next_height;
            }
            const auto& target = renderer.surface();
            require(target.width == width && target.height == height, "Viewport not committed atomically");
            const auto hash = fingerprint(target);
            if (!valid || event == "idle" || event == "idle_after_retry") require(hash == prior_frame, "Frame unexpectedly changed");
            std::cout << "{\"event\":";
            wire::string(std::cout, event);
            std::cout << ",\"submitted\":" << (result.submitted ? "true" : "false") << ",\"rolled_back\":"
                      << (result.rolled_back ? "true" : "false") << ",\"viewport\":[" << width << ',' << height
                      << "],\"digest\":\"" << std::hex << hash << std::dec << "\",\"us\":[" << edit_us + result.validate_us << ','
                      << result.prepare_us << ',' << result.execute_us << ',' << result.publish_us << "],\"counts\":";
            emit_counts(result.counts);
            if (small) {
                std::cout << ",\"scene\":";
                scene(root);
                std::cout << ",\"pixels\":";
                wire::string(std::cout, pixels_hex(target));
            }
            std::cout << '}';
            prior_frame = hash;
        }
        std::weak_ptr<const Node> weak_root = root, weak_child = root->children.front();
        root.reset();
        require(weak_root.expired() && weak_child.expired(), "Retained renderer owned immutable scene source");
        require(renderer.cache_size() <= 8192, "Renderer cache bound exceeded");
        std::cout << "],\"source_released\":true}";
    }
    std::cout << "]}\n";
}

int main(int argc, char** argv) try {
    require(argc == 3 || argc == 4, "Usage: <immediate|display|retained|dirty> <0|32|128|512> [--check]");
    const std::string_view name = argv[1];
    Mode mode;
    if (name == "immediate") mode = Mode::immediate;
    else if (name == "display") mode = Mode::display;
    else if (name == "retained") mode = Mode::retained;
    else if (name == "dirty") mode = Mode::dirty;
    else throw std::invalid_argument("Unknown rendering mode");
    const int size = std::stoi(argv[2]);
    const bool check = argc == 4 && std::string_view(argv[3]) == "--check";
    require(argc == 3 || check, "Unknown option");
    require((check && size == 0) || size == 32 || size == 128 || size == 512, "Unknown scene size");
    require(check || !instrumented, "Timing requires an uninstrumented executable");
    std::cout << std::setprecision(12);
    run(mode, name, size, check);
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
