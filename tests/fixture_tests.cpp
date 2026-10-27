#include <graphics-ui/research/fixtures.hpp>
#include <iostream>
#include <stdexcept>
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)
int main() try {
    using namespace graphics_ui::research;
    SettingsModel s;
    CHECK(s.valid());
    s.volume = 75; s.notifications = false; s.language = "한국어";
    s.username = ""; CHECK(!s.save()); CHECK(s.save_count == 0);
    s.username = "홍길동"; s.dark = false;
    CHECK(s.save()); CHECK(s.save_count == 1); CHECK(utf8_length(s.username) == 3);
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
