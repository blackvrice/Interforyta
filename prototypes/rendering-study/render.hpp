#pragma once

#include <compare>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace graphics_ui::rendering_study {

struct Rect {
    int x{}, y{}, w{}, h{};
    auto operator<=>(const Rect&) const = default;
    bool empty() const { return w <= 0 || h <= 0; }
};
using Pixel = std::uint32_t;
inline constexpr Pixel background = 0xff201810;

struct Brush {
    Rect rect;
    Pixel color{};
    unsigned texture{};
    auto operator<=>(const Brush&) const = default;
};
struct Node;
using Tree = std::shared_ptr<const Node>;
struct Node {
    std::string id;
    int x{}, y{};
    bool visible = true;
    std::optional<Rect> clip;
    std::optional<Brush> brush;
    std::vector<Tree> children;
};
inline Tree node(Node value) { return std::make_shared<const Node>(std::move(value)); }

template<class Edit>
Tree edit(const Tree& root, std::string_view id, const Edit& operation) {
    if (root->id == id) {
        Node changed = *root;
        operation(changed);
        return node(std::move(changed));
    }
    for (std::size_t i = 0; i < root->children.size(); ++i) {
        auto changed = edit(root->children[i], id, operation);
        if (!changed) continue;
        Node parent = *root;
        parent.children[i] = std::move(changed);
        return node(std::move(parent));
    }
    return {};
}

enum class Mode { immediate, display, retained, dirty };
struct Counters {
    unsigned visited{}, reused{}, draws{}, batches{}, fragments{}, dirty_tiles{}, painted_pixels{}, restored_pixels{};
};
struct Observation {
    bool submitted{}, rolled_back{};
    double validate_us{}, prepare_us{}, execute_us{}, publish_us{};
    Counters counts;
};
struct Surface {
    int width{}, height{};
    std::vector<Pixel> pixels;
};
void validate(const Tree& root, int width, int height);

struct Draw {
    std::string id;
    Brush brush;
    Rect clip;
    auto operator<=>(const Draw&) const = default;
};

class Renderer {
    struct Context {
        int x{}, y{};
        Rect clip;
        auto operator<=>(const Context&) const = default;
    };
    struct Resolved;
    using Graph = std::shared_ptr<const Resolved>;
    struct Entry { Context inherited; Graph graph; };
    using WeakTree = std::weak_ptr<const Node>;
    using List = std::vector<Draw>;
    using SharedList = std::shared_ptr<const List>;
    Mode mode_;
    Surface surface_;
    SharedList last_commands_;
    Graph last_graph_;
    std::map<WeakTree, Entry, std::owner_less<WeakTree>> cache_;

    Graph resolve(const Tree& tree, Context inherited, Counters& counts);
public:
    explicit Renderer(Mode mode) : mode_(mode) {}
    const Surface& surface() const { return surface_; }
    std::size_t cache_size() const { return cache_.size(); }
    Observation render(const Tree& tree, int width, int height, bool fail_after_draw = false);
};

} // namespace graphics_ui::rendering_study
