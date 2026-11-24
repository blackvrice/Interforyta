#include <graphics-ui/core/controls.hpp>

#include "layout_geometry.hpp"

#include <new>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>

namespace graphics_ui::core {
namespace {
bool validUtf8(std::string_view text) noexcept {
    // Unicode Table 3-7. Only the second byte has a restricted continuation range.
    std::size_t index{};
    while (index < text.size()) {
        const auto lead = static_cast<unsigned char>(text[index++]);
        if (lead < 0x80) continue;
        if (lead < 0xc2 || lead > 0xf4) return false;
        const std::size_t tails = lead <= 0xdf ? 1 : (lead <= 0xef ? 2 : 3);
        if (tails > text.size() - index) return false;
        const auto second = static_cast<unsigned char>(text[index]);
        if ((lead == 0xe0 && second < 0xa0) || (lead == 0xed && second > 0x9f) ||
            (lead == 0xf0 && second < 0x90) || (lead == 0xf4 && second > 0x8f)) return false;
        for (std::size_t tail = 0; tail < tails; ++tail) {
            const auto byte = static_cast<unsigned char>(text[index++]);
            if (byte < 0x80 || byte > 0xbf) return false;
        }
    }
    return true;
}

bool validDraw(const FillRect& draw) noexcept { return detail::validRect(draw.bounds); }

bool validText(LayoutRect bounds, FontId font, double em_size, std::string_view text) noexcept {
    return detail::validRect(bounds) && font != 0 && std::isfinite(em_size) && em_size > 0 && validUtf8(text);
}

bool validDraw(const DrawText& draw) noexcept {
    return validText(draw.bounds, draw.font, draw.em_size, draw.utf8);
}

Result<RenderCommand> translate(const DrawCommand& draw, const LayoutRect& origin) {
    if (draw.valueless_by_exception()) return std::unexpected(ErrorCode::invalid_argument);
    return std::visit([&](const auto& primitive) -> Result<RenderCommand> {
        if (!validDraw(primitive)) return std::unexpected(ErrorCode::invalid_argument);
        const auto& bounds = primitive.bounds;
        const LayoutRect placed{origin.x + bounds.x, origin.y + bounds.y, bounds.width, bounds.height};
        if (!detail::validRect(placed)) return std::unexpected(ErrorCode::limit_exceeded);
        auto result = primitive;
        result.bounds = placed;
        return result;
    }, draw);
}

template<class Draw>
bool record(const Draw& draw, std::optional<LayoutRect> clip, std::vector<RecordedDraw>& output) {
    if (!validDraw(draw)) return false;
    if constexpr (std::is_same_v<Draw, DrawText>) {
        if (draw.utf8.empty()) return true;
    }
    if (draw.color.alpha == 0) return true;
    const auto visible = clip ? detail::intersectRects(draw.bounds, *clip) : draw.bounds;
    if (visible.width > 0 && visible.height > 0) output.push_back({draw, clip, visible});
    return true;
}
} // namespace

Result<DrawText> makeText(LayoutRect bounds, std::string_view utf8, const StyleProperties& style) {
    if (!validText(bounds, style.font.font, style.font.em_size, utf8))
        return std::unexpected(ErrorCode::invalid_argument);
    try {
        return DrawText{bounds, style.font.font, style.font.em_size, std::string(utf8), style.ink};
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    } catch (const std::length_error&) {
        return std::unexpected(ErrorCode::limit_exceeded);
    }
}

Result<DisplayList> buildDisplayList(const LayoutFrame& frame, std::span<const RenderNode> nodes) {
    try {
        const auto boxes = frame.boxes();
        DisplayList list;
        list.tree_revision_ = frame.treeRevision();
        if (boxes.empty()) {
            if (!nodes.empty()) return std::unexpected(ErrorCode::stale_handle);
            return list;
        }

        std::unordered_map<std::uint64_t, std::size_t> indices;
        indices.reserve(boxes.size());
        for (std::size_t index = 0; index < boxes.size(); ++index) {
            indices.emplace(boxes[index].component.generation(), index);
        }
        std::vector<const RenderNode*> paint(boxes.size());
        for (const auto& node : nodes) {
            const auto found = indices.find(node.component.generation());
            if (found == indices.end() || boxes[found->second].component != node.component)
                return std::unexpected(ErrorCode::stale_handle);
            if (paint[found->second]) return std::unexpected(ErrorCode::invalid_argument);
            paint[found->second] = &node;
        }

        struct Scope { std::size_t index; bool clip; };
        std::vector<Scope> stack(0);
        const auto closeScope = [&] {
            if (stack.back().clip) list.commands_.emplace_back(PopClip{});
            stack.pop_back();
        };
        for (std::size_t index = 0; index < boxes.size(); ++index) {
            const auto& box = boxes[index];
            const auto* node = paint[index];
            while (!stack.empty() && box.parent_index != stack.back().index) closeScope();
            // The root provides a viewport clip. Other scopes clip their subtree only when requested.
            const bool clip = index == 0 || (node && node->clip_to_bounds);
            if (clip) list.commands_.emplace_back(PushClip{box.bounds});
            if (node) {
                for (const auto& draw : node->draws) {
                    auto command = translate(draw, box.bounds);
                    if (!command) return std::unexpected(command.error());
                    list.commands_.push_back(std::move(*command));
                }
            }
            stack.push_back({index, clip});
        }
        while (!stack.empty()) closeScope();
        return list;
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    } catch (const std::length_error&) {
        return std::unexpected(ErrorCode::limit_exceeded);
    }
}

Result<void> MockRenderer::replay(const DisplayList& list) {
    return replay(list.commands(), list.treeRevision());
}

Result<void> MockRenderer::replay(std::span<const RenderCommand> commands, std::uint64_t tree_revision) {
    try {
        auto next = std::make_unique<RenderRecording>();
        next->tree_revision_ = tree_revision;
        std::vector<LayoutRect> clips(0);
        for (const auto& command : commands) {
            if (command.valueless_by_exception()) return std::unexpected(ErrorCode::invalid_argument);
            if (const auto* clip = std::get_if<PushClip>(&command)) {
                if (!detail::validRect(clip->bounds)) return std::unexpected(ErrorCode::invalid_argument);
                clips.push_back(clips.empty() ? clip->bounds : detail::intersectRects(clips.back(), clip->bounds));
            } else if (std::holds_alternative<PopClip>(command)) {
                if (clips.empty()) return std::unexpected(ErrorCode::invalid_argument);
                clips.pop_back();
            } else {
                const auto active = clips.empty() ? std::nullopt : std::optional{clips.back()};
                const auto* rect = std::get_if<FillRect>(&command);
                const bool valid = rect ? record(*rect, active, next->draws_) : record(std::get<DrawText>(command), active, next->draws_);
                if (!valid) return std::unexpected(ErrorCode::invalid_argument);
            }
        }
        if (!clips.empty()) return std::unexpected(ErrorCode::invalid_argument);
        last_ = std::move(next);
        return {};
    } catch (const std::bad_alloc&) {
        return std::unexpected(ErrorCode::out_of_memory);
    } catch (const std::length_error&) {
        return std::unexpected(ErrorCode::limit_exceeded);
    }
}

} // namespace graphics_ui::core
