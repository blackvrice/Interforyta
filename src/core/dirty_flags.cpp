#include <graphics-ui/core/dirty_flags.hpp>

namespace graphics_ui::core {

void DirtyTracker::resize(std::size_t node_count) {
    flags_.assign(node_count, DirtyFlag::none);
    dirty_list_.clear();
    dirty_list_.reserve(node_count < 64 ? node_count : 64);
    summary_ = DirtyFlag::none;
    ++generation_;
}

void DirtyTracker::clear() noexcept {
    for (const std::size_t idx : dirty_list_) {
        if (idx < flags_.size()) {
            flags_[idx] = DirtyFlag::none;
        }
    }
    dirty_list_.clear();
    summary_ = DirtyFlag::none;
}

void DirtyTracker::markDirty(std::size_t node_index, DirtyFlag flags) {
    if (node_index >= flags_.size() || flags == DirtyFlag::none) {
        return;
    }
    const DirtyFlag prev = flags_[node_index];
    if (prev == DirtyFlag::none) {
        dirty_list_.push_back(node_index);
    }
    flags_[node_index] |= flags;
    summary_ |= flags;
    if (flags_[node_index] != prev) {
        ++generation_;
    }
}

void DirtyTracker::markDirtyWithAncestors(std::size_t node_index,
                                          DirtyFlag flags,
                                          std::span<const std::optional<std::size_t>> parent_indices) {
    if (node_index >= flags_.size() || flags == DirtyFlag::none) {
        return;
    }

    // 텍스트/구조 변경은 Measure + Arrange + Render를 자동으로 수반한다.
    DirtyFlag effective = flags;
    if (hasAnyFlag(flags, DirtyFlag::structure | DirtyFlag::text)) {
        effective |= (DirtyFlag::measure | DirtyFlag::arrange | DirtyFlag::render);
    } else if (hasAnyFlag(flags, DirtyFlag::measure)) {
        effective |= (DirtyFlag::arrange | DirtyFlag::render);
    } else if (hasAnyFlag(flags, DirtyFlag::arrange | DirtyFlag::transform)) {
        effective |= DirtyFlag::render;
    }

    markDirty(node_index, effective);

    // 색상/배경 전용 변경(style | render)은 레이아웃 조상 전파를 하지 않는다.
    if (!hasAnyFlag(effective, DirtyFlag::structure | DirtyFlag::measure | DirtyFlag::arrange)) {
        return;
    }

    const DirtyFlag ancestor_mask = hasAnyFlag(effective, DirtyFlag::structure | DirtyFlag::measure)
        ? (DirtyFlag::measure | DirtyFlag::arrange)
        : DirtyFlag::arrange;

    std::size_t cur = node_index;
    std::size_t guard = flags_.size();
    while (cur < parent_indices.size() && parent_indices[cur].has_value() && guard-- > 0) {
        const std::size_t parent = *parent_indices[cur];
        if (parent >= flags_.size()) {
            break;
        }
        // 이미 조상이 필요한 레이아웃 무효화 비트를 모두 갖고 있으면 상위도 이미 전파된 상태이므로 조기 종료.
        const auto cur_bits = static_cast<std::uint16_t>(flags_[parent]);
        const auto req_bits = static_cast<std::uint16_t>(ancestor_mask);
        if ((cur_bits & req_bits) == req_bits) {
            break;
        }
        markDirty(parent, ancestor_mask);
        cur = parent;
    }
}

DirtyFlag DirtyTracker::flagsOf(std::size_t node_index) const noexcept {
    if (node_index >= flags_.size()) {
        return DirtyFlag::none;
    }
    return flags_[node_index];
}

bool DirtyTracker::needsLayout() const noexcept {
    return hasAnyFlag(summary_, DirtyFlag::structure | DirtyFlag::measure | DirtyFlag::arrange | DirtyFlag::text);
}

bool DirtyTracker::needsRender() const noexcept {
    return hasAnyFlag(summary_, DirtyFlag::render | DirtyFlag::style | DirtyFlag::transform | DirtyFlag::arrange | DirtyFlag::measure | DirtyFlag::structure | DirtyFlag::text);
}

void DirtyTracker::collectDirtyNodes(DirtyFlag mask, std::vector<std::size_t>& out) const {
    out.clear();
    if (!hasAnyFlag(summary_, mask)) {
        return;
    }
    for (const std::size_t idx : dirty_list_) {
        if (idx < flags_.size() && hasAnyFlag(flags_[idx], mask)) {
            out.push_back(idx);
        }
    }
}

} // namespace graphics_ui::core
