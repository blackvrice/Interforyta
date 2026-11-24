#include <graphics-ui/core/core.hpp>

using namespace graphics_ui::core;
static_assert(version.major == 0 && version.minor == 0 && version.patch == 1);

int main() {
    auto buffer = ByteBuffer::create(8);
    if (!buffer || buffer->bytes().size() != 8 || buffer->bytes().front() != std::byte{0}) return 1;
    buffer->bytes().back() = std::byte{42};
    const auto& read_only = *buffer;
    return read_only.bytes().back() == std::byte{42} ? 0 : 1;
}
