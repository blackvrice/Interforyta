#pragma once

#include <algorithm>
#include <compare>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace graphics_ui::flex_layout {

inline constexpr int limit = 32768;
struct Size { int width{}, height{}; auto operator<=>(const Size&) const = default; };
struct Offer {
    Size size;
    bool exact_width{}, exact_height{};
    auto operator<=>(const Offer&) const = default;
};

enum class Unit { automatic, dip, percent };
struct Length {
    Unit unit = Unit::automatic;
    int value{};
    static Length dip(int n) { return {Unit::dip, n}; }
    static Length percent(int n) { return {Unit::percent, n}; }
};
struct Axis { Length preferred; int min{}, max = limit; };
enum class Kind { box, text, row, column, grid };
enum class Align { start, center, end, stretch, baseline };
enum class Justify { start, center, end, space_between };

struct Node;
using Tree = std::shared_ptr<const Node>;
struct Node {
    std::string id;
    Kind kind = Kind::box;
    Axis width, height;
    Length basis;
    int grow{}, shrink = 1, padding{}, gap{}, columns = 1;
    Align align = Align::start;
    Justify justify = Justify::start;
    std::optional<Align> align_self;
    bool wrap{}, visible = true, text_wrap = true;
    std::string text, family = "Segoe UI";
    int font_size = 16;
    std::vector<Tree> children;
};

inline Tree node(Node value) { return std::make_shared<const Node>(std::move(value)); }
void validate(const Tree& root);

// Edits are staged against an immutable root. Validate before publishing the result.
template<class Edit>
Tree replace(const Tree& root, std::string_view id, const Edit& edit) {
    if (root->id == id) {
        Node copy = *root;
        edit(copy);
        return node(std::move(copy));
    }
    for (std::size_t i = 0; i < root->children.size(); ++i) {
        auto changed = replace(root->children[i], id, edit);
        if (!changed) continue;
        Node copy = *root;
        copy.children[i] = std::move(changed);
        return node(std::move(copy));
    }
    return {};
}

struct Track { int base{}, min{}, max{}, grow{}, shrink{}; };
std::vector<int> distribute(const std::vector<Track>& tracks, int space);

struct TextMetrics {
    int width{}, height{}, baseline{}, min_width{}, lines{};
    auto operator<=>(const TextMetrics&) const = default;
};
class Fonts {
public:
    virtual ~Fonts() = default;
    virtual TextMetrics measure(std::string_view text, std::string_view family, int size, int width, bool wrap) const = 0;
};

struct Box {
    std::string id;
    int x{}, y{}, width{}, height{}, baseline{}, overflow_x{}, overflow_y{};
    auto operator<=>(const Box&) const = default;
};
struct Geometry;
struct Placement { int x{}, y{}; std::shared_ptr<const Geometry> child; };
struct Geometry {
    Box box;
    std::vector<Placement> children;
};
std::vector<Box> record(const std::shared_ptr<const Geometry>& layout);

struct Counts {
    unsigned layout_misses{}, layout_hits{}, intrinsic_misses{}, intrinsic_hits{}, font_calls{}, evictions{};
};

class Engine {
    using WeakTree = std::weak_ptr<const Node>;
    template<class T> struct Entry { T value; std::uint64_t used; };
    struct Intrinsic { Size preferred; TextMetrics text; };
    struct CachedNode {
        std::optional<Entry<Intrinsic>> intrinsic;
        std::map<Offer, Entry<std::shared_ptr<const Geometry>>> offers;
    };
    using Cache = std::map<WeakTree, CachedNode, std::owner_less<WeakTree>>;

    std::shared_ptr<const Fonts> fonts_;
    Cache cache_;
    bool cached_;
    std::uint64_t pass_{};
    Counts counts_;
    unsigned work_{};

    Intrinsic intrinsic(const Tree& tree);
    Intrinsic compute_intrinsic(const Tree& tree);
    std::shared_ptr<const Geometry> arrange(const Tree& tree, Offer offer);
    std::shared_ptr<const Geometry> compute(const Tree& tree, Offer offer);
    TextMetrics text_metrics(const Node& n, int width, bool wrap);
    void prune();

public:
    Engine(std::shared_ptr<const Fonts> fonts, bool cached);
    void set_fonts(std::shared_ptr<const Fonts> fonts);
    void clear() { cache_.clear(); }
    std::size_t entries() const;
    Counts counts() const { return counts_; }
    // The caller validates edited input before invoking solve. A failed solve drops partial entries.
    std::shared_ptr<const Geometry> solve(const Tree& root, Offer offer);
};

} // namespace graphics_ui::flex_layout
