#include <graphics-ui/core/frame_arena.hpp>

#include <algorithm>
#include <cstdlib>
#include <new>
#include <vector>

#if defined(INTERFORYTA_HAS_AXIONTELA)
#include <axiontela/memory/Arena.hpp>
#endif

namespace graphics_ui::core {

struct FrameArena::Impl final : std::pmr::memory_resource {
#if defined(INTERFORYTA_HAS_AXIONTELA)
    axiontela::Arena arena;
    explicit Impl(std::size_t block_size) : arena(block_size) {}
#else
    struct Block {
        std::byte* data{};
        std::size_t size{};
    };
    std::size_t block_size;
    std::vector<Block> blocks;
    std::size_t current_block{};
    std::size_t current_offset{};

    explicit Impl(std::size_t bs) : block_size(std::max<std::size_t>(bs, 4096)) {}
    ~Impl() override { releaseBlocks(); }

    void releaseBlocks() noexcept {
        for (const auto& b : blocks) {
            ::operator delete(b.data, std::align_val_t{alignof(std::max_align_t)});
        }
        blocks.clear();
        current_block = 0;
        current_offset = 0;
    }

    bool addBlock(std::size_t minimum) noexcept {
        const std::size_t sz = std::max(block_size, minimum);
        void* raw = ::operator new(sz, std::align_val_t{alignof(std::max_align_t)}, std::nothrow);
        if (!raw) return false;
        blocks.push_back(Block{static_cast<std::byte*>(raw), sz});
        current_block = blocks.size() - 1;
        current_offset = 0;
        return true;
    }
#endif

    std::uint64_t allocations{};
    std::uint64_t bytes_allocated{};
    std::uint64_t peak_bytes{};
    std::uint64_t resets{};

    void* allocateRaw(std::size_t bytes, std::size_t alignment) noexcept {
        if (alignment == 0 || (alignment & (alignment - 1)) != 0) {
            alignment = alignof(std::max_align_t);
        }
        const std::size_t req = std::max<std::size_t>(bytes, 1);
#if defined(INTERFORYTA_HAS_AXIONTELA)
        void* ptr = arena.allocate(req, alignment);
        if (ptr) {
            ++allocations;
            bytes_allocated += req;
            peak_bytes = std::max<std::uint64_t>(peak_bytes, arena.bytesUsed());
        }
        return ptr;
#else
        if (blocks.empty() && !addBlock(req + alignment)) {
            return nullptr;
        }
        while (true) {
            auto& blk = blocks[current_block];
            const auto base = reinterpret_cast<std::uintptr_t>(blk.data + current_offset);
            const auto aligned = (base + alignment - 1) & ~(alignment - 1);
            const std::size_t pad = static_cast<std::size_t>(aligned - base);
            if (current_offset + pad + req <= blk.size) {
                void* out = blk.data + current_offset + pad;
                current_offset += pad + req;
                ++allocations;
                bytes_allocated += req;
                std::uint64_t used = 0;
                for (std::size_t i = 0; i < current_block; ++i) used += blocks[i].size;
                used += current_offset;
                peak_bytes = std::max(peak_bytes, used);
                return out;
            }
            if (current_block + 1 < blocks.size()) {
                ++current_block;
                current_offset = 0;
                continue;
            }
            if (!addBlock(req + alignment)) {
                return nullptr;
            }
        }
#endif
    }

    void resetAll() noexcept {
#if defined(INTERFORYTA_HAS_AXIONTELA)
        arena.reset();
#else
        current_block = 0;
        current_offset = 0;
#endif
        bytes_allocated = 0;
        ++resets;
    }

    void releaseAll() noexcept {
#if defined(INTERFORYTA_HAS_AXIONTELA)
        arena.release();
#else
        releaseBlocks();
#endif
        bytes_allocated = 0;
    }

    std::uint64_t capacityBytes() const noexcept {
#if defined(INTERFORYTA_HAS_AXIONTELA)
        return arena.bytesReserved();
#else
        std::uint64_t cap = 0;
        for (const auto& b : blocks) cap += b.size;
        return cap;
#endif
    }

protected:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override {
        void* p = allocateRaw(bytes, alignment);
        if (!p) throw std::bad_alloc();
        return p;
    }

    void do_deallocate(void*, std::size_t, std::size_t) override {
        // 선형 프레임 아레나: 개별 해제는 no-op, reset()에서 일괄 회수한다.
    }

    bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
        return this == &other;
    }
};

FrameArena::FrameArena(std::size_t block_size) : impl_(std::make_unique<Impl>(block_size)) {}
FrameArena::FrameArena(FrameArena&&) noexcept = default;
FrameArena& FrameArena::operator=(FrameArena&&) noexcept = default;
FrameArena::~FrameArena() noexcept = default;

void* FrameArena::allocate(std::size_t bytes, std::size_t alignment) noexcept {
    return impl_->allocateRaw(bytes, alignment);
}

std::pmr::memory_resource& FrameArena::resource() noexcept {
    return *impl_;
}

void FrameArena::reset() noexcept {
    impl_->resetAll();
}

void FrameArena::release() noexcept {
    impl_->releaseAll();
}

FrameArenaStats FrameArena::stats() const noexcept {
    return FrameArenaStats{
        impl_->allocations,
        impl_->bytes_allocated,
        impl_->peak_bytes,
        impl_->capacityBytes(),
        impl_->resets,
#if defined(INTERFORYTA_HAS_AXIONTELA)
        true
#else
        false
#endif
    };
}

} // namespace graphics_ui::core
