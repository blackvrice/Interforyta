#include "settings.hpp"
#include "settings_fixture.hpp"
#include "screens.hpp"

namespace graphics_ui::example {

void settingsFixture(const ScreenCapture& capture) {
    using fixture_case::Action;
    Settings settings;
    const auto current = [&] {
        return fixture_case::SettingsModel{static_cast<int>(settings.volume()), settings.notifications(),
            settings.language(), settings.name(), settings.dark(), static_cast<int>(settings.saveCount())};
    };
    const auto render = [&] { settings.render(fixture_case::size[0], fixture_case::size[1]); };
    render();
    require(current() == fixture_case::initial() && std::ranges::equal(languages, fixture_case::languages),
            "Settings model or available languages differ from the common fixture");
    require(settings.frame().boxes().front().bounds == LayoutRect{0, 0, double(fixture_case::size[0]), double(fixture_case::size[1])},
            "Settings viewport differs from the common fixture");
    capture("initial-dark", settings.frame(), settings.displayList());
    for (const auto& event : fixture_case::events) {
        switch (event.action) {
        case Action::set_volume:
            checked(settings.input().setFocus(settings.handle(Control::volume)), "focus fixture slider");
            for (int attempts = 0; attempts < 5 && settings.volume() != event.number; ++attempts)
                require(settings.keyEvent({KeyAction::down, {settings.volume() < event.number ? right_key : left_key}}),
                        "Fixture slider did not handle navigation");
            require(settings.volume() == event.number, "Fixture volume was not applied");
            break;
        case Action::set_notifications:
            if (settings.notifications() != event.boolean) require(settings.click(Control::notifications), "Fixture toggle was not handled");
            require(settings.notifications() == event.boolean, "Fixture notification state was not applied");
            break;
        case Action::set_language: {
            require(settings.click(Control::language), "Fixture language menu did not open");
            render();
            const auto item = std::ranges::find(languages, event.text);
            require(item != languages.end(), "Fixture language option is unavailable");
            auto point = settings.point(Control::language);
            point.y += (item - languages.begin() + 1) * combo_row_height;
            require(settings.pointer(PointerAction::down, point) && settings.pointer(PointerAction::up, point) &&
                    settings.language() == event.text, "Fixture language was not applied");
            break;
        }
        case Action::set_username:
            require(settings.click(Control::username), "Fixture username could not receive focus");
            settings.editName(std::string(event.text));
            break;
        case Action::set_dark:
            if (settings.dark() != event.boolean) require(settings.click(Control::dark), "Fixture theme toggle was not handled");
            require(settings.dark() == event.boolean, "Fixture theme was not applied");
            break;
        case Action::save: {
            const auto before = settings.saveCount();
            require(settings.click(Control::save) == event.accepted &&
                    settings.saveCount() == before + (event.accepted ? 1 : 0), "Fixture Save result differed");
            if (!event.accepted) capture("invalid-dark", settings.frame(), settings.displayList());
            break;
        }
        }
        render();
    }
    require(current() == fixture_case::expected(), "Settings final model differs from the common fixture");
    capture("saved-light", settings.frame(), settings.displayList());
    require(settings.click(Control::username), "Could not focus fixture username boundary");
    const auto session = checked(settings.beginNameInput(), "read username edit session").value();
    std::string maximum;
    for (int scalar = 0; scalar != 32; ++scalar) maximum += "\xf0\x9f\x98\x80";
    require(settings.commitName(session, std::string(33, 'x')) == std::unexpected(ErrorCode::limit_exceeded) &&
            settings.name() == fixture_case::expected().username && settings.commitName(session, maximum).has_value(),
            "Settings did not enforce the 32-scalar fixture boundary");
    settings.close();
    std::cout << "{\"screen\":\"settings\",\"events\":" << fixture_case::events.size()
              << ",\"saves\":1,\"username_scalar_limit\":32,\"status\":\"passed\"}\n";
}

} // namespace graphics_ui::example
