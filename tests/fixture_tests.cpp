#include <graphics-ui/research/fixtures.hpp>
#include "settings_fixture.hpp"
#include <iostream>
#include <stdexcept>
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)
int main() try {
    using namespace graphics_ui::research;
    auto matches = [](const SettingsModel& a, const SettingsModel& b) {
        return a.volume == b.volume && a.notifications == b.notifications && a.language == b.language &&
            a.username == b.username && a.dark == b.dark && a.save_count == b.save_count;
    };
    CHECK(matches(SettingsModel{}, fixture_case::initial()));
    auto s = fixture_case::initial();
    CHECK(s.valid());
    using fixture_case::Action;
    for (const auto& event : fixture_case::events) {
        switch(event.action) {
        case Action::set_volume: s.volume = event.number; break;
        case Action::set_notifications: s.notifications = event.boolean; break;
        case Action::set_language: s.language = event.text; break;
        case Action::set_username: s.username = event.text; break;
        case Action::set_dark: s.dark = event.boolean; break;
        case Action::save: CHECK(s.save() == event.accepted); break;
        }
    }
    CHECK(matches(s, fixture_case::expected()));
    s.username = std::string(33, 'x'); CHECK(!s.save());
    for (auto malformed : {"\xc0\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xe2\x82"}) {
        s.username = malformed; CHECK(!s.valid());
    }
    CHECK(utf8_length("a😀한") == 3);
    auto r = visible_range(100000, 0, 400, 40);
    CHECK(r.begin == 0 && r.end == 12);
    r = visible_range(100000, 99999999, 400, 40);
    CHECK(r.begin == 99988 && r.end == 100000);
    CHECK(visible_range(0, 10, 400, 40).end == 0);
    CHECK(visible_range(100, 10, 0, 40).end == 0);
    bool threw = false;
    try { (void)visible_range(10, 0, 20, 0); } catch (const std::invalid_argument&) { threw = true; }
    CHECK(threw);
    std::cout << "Settings, UTF-8 and virtual-list fixture contracts passed\n";
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
