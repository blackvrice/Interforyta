#include "example.hpp"

#include <graphics-ui/core/controls.hpp>
#include <graphics-ui/core/state_store.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <locale>

namespace {
using namespace graphics_ui::example;
constexpr std::string_view counter_caption = "Count: ";

void runCounter() {
    const auto tree = checked(ComponentTree::create(), "create counter tree");
    const std::array<ComponentSpec, 3> declaration{{{std::nullopt, 1, 0}, {0, 2, 1}, {0, 3, 2}}};
    checked(tree->commit(declaration), "mount the panel, label and button");
    const auto mounted = checked(tree->snapshot(), "read mounted counter");
    const auto root = mounted.components[0].handle;
    const auto label = mounted.components[1].handle;
    const auto increment = mounted.components[2].handle;

    const auto state = checked(StateStore::create(*tree), "create counter state");
    const auto count = checked(state->define(std::int64_t{0}), "define count");
    const auto input = checked(InputDispatcher::create(*tree), "create counter input");
    Button button(*input, increment);
    checked(button.setEnabled(true), "enable Increment");
    Result<void> activation;
    checked(input->setHandler(increment, [&](const RoutedEvent& event) noexcept {
        const auto action = button.handle(event);
        if (!action) {
            activation = std::unexpected(action.error());
            return EventReply{};
        }
        if (action->activated) {
            const auto current = state->read(count);
            if (!current) activation = std::unexpected(current.error());
            else if (const auto written = state->transact(std::array{StateWrite{count, std::get<std::int64_t>(*current) + 1}}); !written)
                activation = std::unexpected(written.error());
        }
        return action->reply;
    }), "route the mounted button to the counter state");

    // Each frame uses one tree generation for measure, arrange, hit testing and paint.
    const auto draw = [&](std::string_view name, double width, std::int64_t expected) {
        const auto value = std::get<std::int64_t>(checked(state->read(count), "read published count"));
        require(value == expected, "Unexpected counter state");
        auto panel = box(root, LayoutKind::column, width);
        panel.style.padding = {12, 8, 12, 8};
        panel.style.gap = 4;
        const std::array layout{panel, box(label, LayoutKind::leaf, 160, 24), box(increment, LayoutKind::leaf, 160, 28)};
        const auto measured = checked(measureLayout(mounted, layout), "measure counter");
        const auto frame = checked(arrangeLayout(measured), "arrange counter");
        const std::array backdrop{DrawCommand{FillRect{{0, 0, width, measured.size().height}, {24, 32, 48}}}};
        const std::array caption{DrawCommand{DrawText{{0, 0, 160, 24}, 1, 16,
            std::string(counter_caption) + std::to_string(value), {244, 248, 255}}}};
        const std::array control{DrawCommand{FillRect{{0, 0, 160, 28}, {46, 78, 124}}},
            DrawCommand{DrawText{{8, 0, 152, 28}, 1, 14, "Increment", {244, 248, 255}}}};
        const std::array paint{RenderNode{root, false, backdrop}, RenderNode{label, true, caption}, RenderNode{increment, true, control}};
        const auto list = checked(buildDisplayList(frame, paint), "record counter");
        MockRenderer renderer;
        checked(renderer.replay(list), "capture the counter draw commands");
        std::cout << "state " << name << " count=" << value << '\n';
        snapshot(std::cout, name, frame, *renderer.recording());
        return frame;
    };

    const auto initial = draw("initial", 224, 0);
    const auto& button_box = initial.boxes().back().bounds;
    const LayoutPoint click{button_box.x + 1, button_box.y + 1};
    const auto hit = initial.hitTest(click);
    require(hit == increment, "Counter button did not receive the hit");
    for (const auto action : {PointerAction::down, PointerAction::up})
        require(checked(input->dispatchPointer({action, 1, click.x, click.y, PointerButton::primary}, hit), "route Increment").handled,
            "Counter button did not handle the pointer");
    checked(activation, "publish Increment");

    draw("incremented", 224, 1);
    const auto compact = draw("compact", 128, 1);
    require(compact.boxes().back().bounds.width < button_box.width && !compact.hitTest({175, click.y}),
        "A width change did not reduce the button's visible bounds");
    checked(tree->close(), "close counter tree");
    checked(input->close(), "close counter input");
    checked(state->close(), "close counter state");
}
} // namespace

int main() try {
    std::cout.imbue(std::locale::classic());
    runCounter();
    return EXIT_SUCCESS;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return EXIT_FAILURE;
}
