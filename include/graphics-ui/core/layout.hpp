#pragma once

#include <graphics-ui/core/component_tree.hpp>

namespace graphics_ui::core {

struct LayoutSize {
    double width{}, height{};
    bool operator==(const LayoutSize&) const = default;
};

struct LayoutPoint {
    double x{}, y{};
    bool operator==(const LayoutPoint&) const = default;
};

struct LayoutRect {
    double x{}, y{}, width{}, height{};
    bool operator==(const LayoutRect&) const = default;
};

struct LayoutLimits {
    double minimum{};
    std::optional<double> maximum;
    bool operator==(const LayoutLimits&) const = default;
};

struct LayoutConstraints {
    LayoutLimits width, height;
    bool operator==(const LayoutConstraints&) const = default;
};

struct LayoutInsets {
    double left{}, top{}, right{}, bottom{};
};

enum class LayoutKind { leaf, row, column };

struct LayoutStyle {
    LayoutKind kind = LayoutKind::leaf;
    LayoutConstraints limits;
    std::optional<double> preferred_width, preferred_height;
    LayoutInsets padding;
    double gap{};
};

struct LayoutNode {
    using Intrinsic = std::function<Result<LayoutSize>(const LayoutConstraints& content_offer)>;

    ComponentHandle component;
    LayoutStyle style;
    // Called once per visible leaf per measurement. Can report content larger than its offer.
    Intrinsic intrinsic;
};

class LayoutMeasurement {
public:
    [[nodiscard]] std::uint64_t treeRevision() const noexcept { return tree_revision_; }
    [[nodiscard]] LayoutSize size() const noexcept { return nodes_.empty() ? LayoutSize{} : nodes_.front().size; }

private:
    friend struct detail::LayoutPass;
    struct Node {
        ComponentHandle component;
        std::size_t parent, first_child, next_sibling;
        LayoutKind kind;
        LayoutInsets padding;
        double gap;
        LayoutSize size, natural;
    };

    std::uint64_t tree_revision_{};
    std::vector<Node> nodes_;
};

struct LayoutBox {
    ComponentHandle component;
    std::optional<std::size_t> parent_index;
    LayoutRect bounds;
    LayoutSize overflow;
    LayoutRect hit_bounds;
    bool operator==(const LayoutBox&) const = default;
};

class LayoutFrame {
public:
    [[nodiscard]] std::uint64_t treeRevision() const noexcept { return tree_revision_; }
    [[nodiscard]] std::span<const LayoutBox> boxes() const & noexcept { return boxes_; }
    std::span<const LayoutBox> boxes() const && = delete;
    [[nodiscard]] std::optional<ComponentHandle> hitTest(LayoutPoint point) const noexcept;

private:
    friend struct detail::LayoutPass;
    std::uint64_t tree_revision_{};
    std::vector<LayoutBox> boxes_;
};

// Supply one descriptor per mounted component. Descriptors can be in any order.
[[nodiscard]] Result<LayoutMeasurement> measureLayout(const ComponentSnapshot& tree, std::span<const LayoutNode> nodes,
                                                      LayoutConstraints viewport = {});
// Arrange a measurement at a logical origin. Re-measure if size constraints change.
[[nodiscard]] Result<LayoutFrame> arrangeLayout(const LayoutMeasurement& measurement, LayoutPoint origin = {});

} // namespace graphics_ui::core
