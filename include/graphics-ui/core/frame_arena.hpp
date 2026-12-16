#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>

namespace graphics_ui::core {

// 프레임 단위 임시 메모리 통계.
struct FrameArenaStats {
    std::uint64_t allocations{};
    std::uint64_t bytes_allocated{};
    std::uint64_t peak_bytes{};
    std::uint64_t capacity_bytes{};
    std::uint64_t resets{};
    bool using_axiontela{};
};

// 프레임 단위 임시 객체(Layout scratch, Dirty set, Render command staging, Text scratch)용
// 선형 할당기. reset() 이후 기존 블록을 재사용하므로 steady-state 힙 할당이 0이다.
// INTERFORYTA_USE_AXIONTELA=ON 빌드에서는 내부적으로 axiontela::Arena를 사용하며,
// OFF 빌드에서는 외부 의존성 없는 자체 선형 블록 할당기로 동작한다.
class FrameArena {
public:
    explicit FrameArena(std::size_t block_size = 64 * 1024);
    FrameArena(const FrameArena&) = delete;
    FrameArena& operator=(const FrameArena&) = delete;
    FrameArena(FrameArena&&) noexcept;
    FrameArena& operator=(FrameArena&&) noexcept;
    ~FrameArena() noexcept;

    [[nodiscard]] void* allocate(std::size_t bytes, std::size_t alignment = alignof(std::max_align_t)) noexcept;

    // std::pmr 컨테이너(pmr::vector, pmr::unordered_map 등)에 직접 연결 가능한 리소스.
    [[nodiscard]] std::pmr::memory_resource& resource() noexcept;

    // 현재 프레임의 임시 할당을 일괄 회수하고 블록을 재사용한다.
    void reset() noexcept;

    // 예약된 블록을 모두 OS/상위 할당기에 반환한다.
    void release() noexcept;

    [[nodiscard]] FrameArenaStats stats() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace graphics_ui::core
