#include <graphics-ui/core/component_tree.hpp>

#include <array>

using namespace graphics_ui::core;
static_assert(version.major == 0 && version.minor == 0 && version.patch == 1);

int main() {
    auto buffer = ByteBuffer::create(8);
    if (!buffer || buffer->bytes().size() != 8 || buffer->bytes().front() != std::byte{0}) return 1;
    buffer->bytes().back() = std::byte{42};
    const auto& read_only = *buffer;
    if (read_only.bytes().back() != std::byte{42}) return 1;

    auto tree = ComponentTree::create();
    const std::array<ComponentSpec, 2> components{{{std::nullopt, 1, 0}, {0, 2, 1}}};
    if (!tree || (*tree)->commit(components) != 1) return 1;
    const auto mounted = (*tree)->snapshot();
    if (!mounted || mounted->components.size() != 2) return 1;
    const auto child = mounted->components[1].handle;
    bool released{};
    if (!(*tree)->onUnmount(child, [&](ComponentHandle handle) noexcept { released = handle == child; })) return 1;
    if (!(*tree)->close() || !released) return 1;
    return (*tree)->resolve(child) == std::unexpected(ErrorCode::stale_handle) ? 0 : 1;
}
