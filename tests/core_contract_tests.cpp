#include <graphics-ui/core/core.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace {
using graphics_ui::core::ByteBuffer;
using graphics_ui::core::ErrorCode;

static_assert(!std::is_copy_constructible_v<ByteBuffer>);
static_assert(!std::is_copy_assignable_v<ByteBuffer>);
static_assert(std::is_nothrow_move_constructible_v<ByteBuffer>);
static_assert(std::is_nothrow_move_assignable_v<ByteBuffer>);
static_assert(std::is_nothrow_destructible_v<ByteBuffer>);
static_assert(std::is_same_v<decltype(std::declval<const ByteBuffer&>().bytes()), std::span<const std::byte>>);

void check(bool condition, const char* reason) {
    if (!condition) throw std::runtime_error(reason);
}

struct ResourceFailure {};

class TrackingResource final : public std::pmr::memory_resource {
public:
    enum class Failure { none, exhausted, unexpected };
    Failure failure{};
    unsigned allocations{};
    unsigned deallocations{};

private:
    void* allocation_{};
    std::size_t bytes_{};
    std::size_t alignment_{};

    void* do_allocate(std::size_t size, std::size_t alignment) override {
        ++allocations;
        if (failure == Failure::exhausted) throw std::bad_alloc();
        if (failure == Failure::unexpected) throw ResourceFailure{};
        check(allocation_ == nullptr, "Test resource received a second live allocation");
        allocation_ = std::pmr::new_delete_resource()->allocate(size, alignment);
        bytes_ = size;
        alignment_ = alignment;
        return allocation_;
    }

    void do_deallocate(void* address, std::size_t size, std::size_t alignment) noexcept override {
        if (address == nullptr || address != allocation_ || size != bytes_ || alignment != alignment_) std::abort();
        ++deallocations;
        std::pmr::new_delete_resource()->deallocate(address, size, alignment);
        allocation_ = nullptr;
    }

    bool do_is_equal(const std::pmr::memory_resource& rhs) const noexcept override {
        return this == &rhs;
    }
};

void error_contract() {
    TrackingResource memory;
    for (auto [size, alignment] : {std::pair{0u, 16u}, {16u, 0u}, {16u, 12u}}) {
        auto result = ByteBuffer::create(size, alignment, memory);
        check(!result && result.error() == ErrorCode::invalid_argument, "Invalid size or alignment was accepted");
    }
    check(memory.allocations == 0, "Invalid requests reached the resource");

    memory.failure = TrackingResource::Failure::exhausted;
    auto exhausted = ByteBuffer::create(16, 16, memory);
    check(!exhausted && exhausted.error() == ErrorCode::out_of_memory, "std::bad_alloc was not translated");

    memory.failure = TrackingResource::Failure::unexpected;
    try {
        (void)ByteBuffer::create(16, 16, memory);
        throw std::runtime_error("Unexpected resource exception was swallowed");
    } catch (const ResourceFailure&) {
        check(memory.allocations == 2 && memory.deallocations == 0, "Failed allocation changed ownership");
    }
}

void ownership_contract() {
    TrackingResource first;
    TrackingResource second;
    {
        auto left = ByteBuffer::create(19, 64, first);
        auto right = ByteBuffer::create(11, 32, second);
        check(left.has_value() && right.has_value(), "Expected successful allocation");
        auto address = left->bytes().data();
        check(left->bytes().size() == 19 && reinterpret_cast<std::uintptr_t>(address) % 64 == 0,
              "Unexpected buffer extent or alignment");
        check(std::all_of(left->bytes().begin(), left->bytes().end(), [](std::byte value) { return value == std::byte{0}; }),
              "A new buffer must contain zero bytes");
        left->bytes().back() = std::byte{0x64};

        ByteBuffer moved(std::move(*left));
        check(left->bytes().empty() && moved.bytes().data() == address && first.deallocations == 0,
              "Move construction did not transfer storage");

        *right = std::move(moved);
        check(moved.bytes().empty() && right->bytes().data() == address && right->bytes().back() == std::byte{0x64},
              "Move assignment lost bytes or ownership");
        check(first.deallocations == 0 && second.deallocations == 1, "Replacement did not release the old resource");
        auto& alias = *right;
        *right = std::move(alias);
        check(right->bytes().data() == address && first.deallocations == 0, "Self-move released live bytes");
    }
    check(first.allocations == 1 && first.deallocations == 1 && second.allocations == 1 && second.deallocations == 1,
          "Ownership did not release each allocation exactly once");
}
} // namespace

int main() try {
    error_contract();
    ownership_contract();
    std::cout << "Core error and allocation ownership contracts passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
