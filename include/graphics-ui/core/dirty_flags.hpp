#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace graphics_ui::core {

// UI 노드 변경 유형을 세분화해 불필요한 전체 Layout/Render 재계산을 방지한다.
enum class DirtyFlag : std::uint16_t {
    none          = 0,
    structure     = 1u << 0, // 노드 추가/삭제/순서 변경 -> 조상 Measure/Arrange 무효화
    measure       = 1u << 1, // 크기/제약/폰트 변경 -> 조상 Measure/Arrange 무효화
    arrange       = 1u << 2, // 배치/위치 변경 -> Arrange + Render 무효화
    style         = 1u << 3, // 스타일 재해석 필요 (색상/배경만이면 Layout 재계산 생략)
    transform     = 1u << 4, // 변환 행렬 변경 -> Render/HitTest 무효화
    render        = 1u << 5, // 그리기 명령 재생성 필요
    text          = 1u << 6, // 텍스트 내용/스타일 변경 -> Measure/Arrange + Render 무효화
    input         = 1u << 7, // 입력/히트 영역 갱신 필요
    accessibility = 1u << 8, // 시맨틱/접근성 트리 갱신 필요
    all           = 0x01FFu,
};

[[nodiscard]] constexpr DirtyFlag operator|(DirtyFlag a, DirtyFlag b) noexcept {
    return static_cast<DirtyFlag>(static_cast<std::uint16_t>(a) | static_cast<std::uint16_t>(b));
}

[[nodiscard]] constexpr DirtyFlag operator&(DirtyFlag a, DirtyFlag b) noexcept {
    return static_cast<DirtyFlag>(static_cast<std::uint16_t>(a) & static_cast<std::uint16_t>(b));
}

constexpr DirtyFlag& operator|=(DirtyFlag& a, DirtyFlag b) noexcept {
    a = a | b;
    return a;
}

[[nodiscard]] constexpr bool hasAnyFlag(DirtyFlag value, DirtyFlag mask) noexcept {
    return (static_cast<std::uint16_t>(value) & static_cast<std::uint16_t>(mask)) != 0;
}

// 트리 규모에 비례해 O(dirty)로 변경 노드를 추적하고 필요한 범위만 상위 전파하는 추적기.
class DirtyTracker {
public:
    void resize(std::size_t node_count);
    void clear() noexcept;

    // 단일 노드에 플래그를 표시한다. (색상/배경 변경: DirtyFlag::style | DirtyFlag::render -> Layout 무효화 없음)
    void markDirty(std::size_t node_index, DirtyFlag flags);

    // 변경이 레이아웃(structure/measure/text)에 영향을 주면 parent_indices를 따라 조상에 measure|arrange를 전파한다.
    // 이미 조상이 동일한 레이아웃 플래그를 갖고 있으면 조기 종료해 중복 순회를 방지한다.
    void markDirtyWithAncestors(std::size_t node_index,
                                DirtyFlag flags,
                                std::span<const std::optional<std::size_t>> parent_indices);

    [[nodiscard]] DirtyFlag flagsOf(std::size_t node_index) const noexcept;
    [[nodiscard]] DirtyFlag summaryFlags() const noexcept { return summary_; }
    [[nodiscard]] bool needsLayout() const noexcept;
    [[nodiscard]] bool needsRender() const noexcept;
    [[nodiscard]] std::size_t dirtyNodeCount() const noexcept { return dirty_list_.size(); }
    [[nodiscard]] std::uint64_t generation() const noexcept { return generation_; }

    // 지정된 마스크에 해당하는 dirty 노드 인덱스만 O(dirty)로 수집한다.
    void collectDirtyNodes(DirtyFlag mask, std::vector<std::size_t>& out) const;

private:
    std::vector<DirtyFlag> flags_;
    std::vector<std::size_t> dirty_list_;
    DirtyFlag summary_{DirtyFlag::none};
    std::uint64_t generation_{0};
};

} // namespace graphics_ui::core
