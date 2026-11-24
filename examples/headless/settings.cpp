#include "settings.hpp"

#include <cstdlib>
#include <locale>

namespace {
using namespace graphics_ui::example;

void showSettings() {
    Settings settings;
    settings.render(340);
    require(settings.frame().boxes().size() == 10 && settings.frame().boxes().front().bounds == LayoutRect{0, 0, 340, 218},
            "Unexpected Settings geometry");
    settings.print("initial");
    require(settings.click(Control::volume) && settings.click(Control::notifications) && settings.click(Control::language) &&
            settings.click(Control::username), "An edit control did not consume its input");
    settings.editName("");
    require(!settings.click(Control::save) && !settings.saveWithShortcut() && settings.saveCount() == 0 && settings.gateNotices() == 1,
            "Invalid form accepted Save");
    settings.render(340);
    settings.print("invalid");

    settings.editName("홍길동");
    require(settings.click(Control::dark) && settings.saveWithShortcut() && settings.saveCount() == 1 && settings.volume() == 75 &&
            settings.gateNotices() == 2, "Valid form did not produce one Save after re-enabling");
    require(settings.state().transact(std::array{StateWrite{settings.volumeField(), Integer{101}}}) ==
            std::unexpected(ErrorCode::invalid_argument) && settings.volume() == 75, "Invalid volume changed committed state");
    settings.render(280);
    require(settings.frame().boxes().front().bounds == LayoutRect{0, 0, 280, 218}, "Settings resize did not remeasure");
    settings.print("saved-and-resized");
    settings.close();
}

void verifyLifetimes() {
    constexpr unsigned cycles = 64;
    for (unsigned cycle = 0; cycle < cycles; ++cycle) {
        Settings settings;
        settings.render(340);
        const auto save = settings.handle(Control::save);
        const auto name = settings.handle(Control::username);
        const auto position = settings.point(Control::save);
        require(settings.pointer(PointerAction::down, position) && settings.saveSubscribed() &&
                checked(settings.input().focus(), "read focus") == save &&
                checked(settings.input().capturedPointer(pointer_id), "read capture") == save, "Save was not mounted and captured");
        const auto sender = checked(settings.state().sender(), "open sender");
        const std::array delayed{StateWrite{settings.volumeField(), Integer{99}}};
        checked(sender.post(save, delayed), "queue work for the old Save generation");

        settings.mount(false);
        require(!settings.saveSubscribed() && !checked(settings.input().focus(), "read removed focus") &&
                !checked(settings.input().capturedPointer(pointer_id), "read removed capture") && !settings.saveWithShortcut(),
                "Unmount retained subscription or input");
        require(settings.input().dispatchPointer({PointerAction::up, pointer_id, position.x, position.y, PointerButton::primary},
                    settings.frame().hitTest(position)) == std::unexpected(ErrorCode::stale_handle), "Former frame accepted stale input");
        const auto applied = checked(settings.state().drain(), "drain work for removed generation");
        require(applied.size() == 1 && applied.front() == std::unexpected(ErrorCode::stale_handle) && settings.volume() == 50,
                "Work for a removed generation changed state");
        settings.editName("");
        require(settings.gateNotices() == 0, "Removed Save still observed changes");

        settings.mount(true);
        settings.render(280);
        require(settings.handle(Control::save) != save && settings.handle(Control::username) == name && settings.saveSubscribed(),
                "Remount did not replace only the removed generation");
        settings.editName("Guest");
        require(settings.gateNotices() == 1 && settings.click(Control::save) && settings.saveCount() == 1,
                "Remounted Save did not observe state and accept fresh input");
        require(settings.keyEvent({KeyAction::down, {space_key}}) &&
                settings.keyEvent({KeyAction::down, {space_key}, true}) && settings.saveCount() == 2,
                "Focused Save did not activate exactly once on the keyboard");
        settings.editName("");
        require(!checked(settings.input().focus(), "read disabled Save focus") &&
                !settings.keyEvent({KeyAction::down, {enter_key}}) &&
                !settings.click(Control::save) && settings.saveCount() == 2,
                "Disabled Save retained focus or allowed activation");
        require(settings.click(Control::volume) && settings.volume() == 75, "Remount discarded a retained input binding");
        settings.close();
        require(sender.post(save, delayed) == std::unexpected(ErrorCode::closed), "Closed example accepted queued work");
    }
    std::cout << "Verified " << cycles << " complete Settings create/remove/remount/close cycles\n";
}

void verifyStyles() {
    Settings settings;
    MockRenderer rendered;
    const auto panelColor = [&] {
        checked(rendered.replay(settings.displayList()), "replay Settings palette");
        return std::get<FillRect>(rendered.recording()->draws().front().command).color;
    };
    settings.render(340);
    const auto* original_geometry = settings.frame().boxes().data();
    require(panelColor() == RenderColor{24, 32, 48}, "Dark palette did not reach the display list");
    require(settings.click(Control::dark), "Theme control did not consume the click");
    settings.render(340);
    require(panelColor() == RenderColor{242, 245, 252} &&
            settings.styleFrame().changed() == StyleChange{false, true} &&
            settings.frame().boxes().data() == original_geometry, "Palette update did not repaint with retained layout");

    settings.render(279);
    require(settings.frame().boxes().front().bounds == LayoutRect{0, 0, 279, 202} &&
            settings.styleFrame().changed() == StyleChange{true, false}, "Compact rule did not resize the panel");
    settings.render(280);
    require(settings.frame().boxes().front().bounds == LayoutRect{0, 0, 280, 218},
            "Regular rule did not return at the exact breakpoint");
    const auto* title = settings.styleFrame().find(settings.handle(Control::title));
    require(title && title->properties.font == StyleFont{1, 16}, "Title did not retain its class font");
    settings.close();
}
} // namespace

int main(int argc, char* argv[]) {
    try {
        std::cout.imbue(std::locale::classic());
        if (argc == 1) showSettings();
        else if (argc == 2 && std::string_view(argv[1]) == "--verify-lifetimes") verifyLifetimes();
        else if (argc == 2 && std::string_view(argv[1]) == "--verify-style") verifyStyles();
        else throw std::runtime_error("Usage: gui_core_settings [--verify-lifetimes|--verify-style]");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
