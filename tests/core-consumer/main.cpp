#include <graphics-ui/core/input_dispatcher.hpp>
#include <graphics-ui/core/state_store.hpp>

#include <array>

using namespace graphics_ui::core;
static_assert(version.major == 0 && version.minor == 0 && version.patch == 1);

int main() {
    auto buffer = ByteBuffer::create(8);
    if (!buffer || buffer->bytes().size() != 8 || buffer->bytes().front() != std::byte{0}) return 1;
    buffer->bytes().back() = std::byte{42};
    const auto& read_only = *buffer;
    if (read_only.bytes().back() != std::byte{42}) return 1;

    bool released{};
    auto tree = ComponentTree::create();
    const std::array<ComponentSpec, 2> components{{{std::nullopt, 1, 0}, {0, 2, 1}}};
    if (!tree || (*tree)->commit(components) != 1) return 1;
    const auto mounted = (*tree)->snapshot();
    if (!mounted || mounted->components.size() != 2) return 1;
    const auto child = mounted->components[1].handle;
    if (!(*tree)->onUnmount(child, [&, child](ComponentHandle handle) noexcept { released = handle == child; })) return 1;
    auto store = StateStore::create(**tree);
    if (!store) return 1;
    const auto source = (*store)->define(std::int64_t{1});
    if (!source) return 1;
    const auto computed = (*store)->defineComputed(StateType::integer, [&](const StateReader& read) -> Result<StateValue> {
        auto value = read.read(*source);
        if (!value) return value;
        return std::get<std::int64_t>(*value) + 1;
    });
    if (!computed) return 1;
    bool noticed{};
    const auto observer = (*store)->subscribe(*computed, child, [&](const StateChange& change) noexcept {
        noticed = change.revision == 1 && change.value == StateValue{std::int64_t{5}};
    });
    const auto sender = (*store)->sender();
    if (!observer || !sender || !sender->post(child, std::array{StateWrite{*source, std::int64_t{4}}})) return 1;
    const auto results = (*store)->drain();
    if (!results || results->size() != 1 || results->front() != 1 || !noticed) return 1;
    auto input = InputDispatcher::create(**tree);
    if (!input || !(*input)->setFocusable(child, true) || !(*input)->setFocus(child)) return 1;
    const KeyChord shortcut{83, KeyModifiers::control};
    if (!(*input)->setShortcut(child, shortcut, [&](const KeyEvent&) noexcept {
        return (*store)->transact(std::array{StateWrite{*source, std::int64_t{6}}}) == 2;
    })) return 1;
    const auto dispatched = (*input)->dispatchKey({KeyAction::down, shortcut});
    if (!dispatched || !dispatched->handled || (*store)->read(*computed) != StateValue{std::int64_t{7}}) return 1;
    if (!(*input)->capturePointer(1, child) || !(*tree)->close() || !released || observer->active()) return 1;
    if ((*input)->focus()->has_value() || (*input)->capturedPointer(1)->has_value()) return 1;
    return (*tree)->resolve(child) == std::unexpected(ErrorCode::stale_handle) ? 0 : 1;
}
