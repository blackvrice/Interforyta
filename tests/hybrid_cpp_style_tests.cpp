#include "app.hpp"
#include <iostream>
#include <sstream>
namespace h = graphics_ui::hybrid;
namespace pc = graphics_ui::prototype_contract;
void check(bool value, const char* text) { if (!value) throw std::runtime_error(text); }
std::string encode(const pc::Frame& frame) { std::ostringstream out; pc::detail::frame(out, frame); return out.str(); }
std::string read(const std::filesystem::path& path) { std::ifstream input(path, std::ios::binary); return {(std::istreambuf_iterator<char>(input)), {}}; }
std::string replace(std::string text, const std::string& before, const std::string& after) {
    auto at = text.find(before); check(at != std::string::npos, "Missing native mutation anchor"); text.replace(at, before.size(), after); return text;
}
template<class F> void rejects(F operation) { bool caught = false; try { operation(); } catch (const std::exception&) { caught = true; } check(caught, "Expected Hybrid rejection"); }
int main() try {
    const auto base = read(GUI_HYBRID_DEFAULT_STYLE); auto styles = h::styles(GUI_HYBRID_DEFAULT_STYLE);
    const auto original = styles->snapshot();
    const std::vector<std::pair<std::string, std::string>> invalid = {
        {replace(base, "style 1;", "style 2;"), "E_STYLE_VERSION"}, {replace(base, "margin: 24;", "margin: 24"), "E_STYLE_PARSE"},
        {replace(base, "margin: 24;", "margin: 24; margin: 25;"), "E_STYLE_DUP"}, {replace(base, "margin: 24;", "unknown: 24;"), "E_STYLE_NAME"},
        {replace(base, "  line_height: 32;\n", ""), "E_STYLE_REQUIRED"}, {replace(base, "#151922", "#nope00"), "E_STYLE_COLOR"},
        {replace(base, "dashboard_columns: 3;", "dashboard_columns: 0;"), "E_STYLE_RANGE"},
        {replace(base, "dashboard_columns: 3;", "dashboard_columns: 99999999999999999;"), "E_STYLE_RANGE"},
        {replace(base, "margin: 24;", "margin: 600;"), "E_STYLE_LAYOUT"},
        {replace(base, "fill: accent;", "fill: missing;"), "E_STYLE_NAME"},
        {base + "\ntheme dark {}", "E_STYLE_DUP"}, {base + "\nrule button {}", "E_STYLE_DUP"},
        {replace(base, "ink: text;", "ink: text; ink: text;"), "E_STYLE_DUP"},
        {base + "\nunknown {}", "E_STYLE_NAME"}, {base + std::string(65537, ' '), "E_STYLE_LIMIT"},
        {base + std::string(1, static_cast<char>(0xff)), "E_STYLE_UTF8"}
    };
    for (const auto& [text, code] : invalid) {
        bool caught = false;
        try { styles->reload(text, "unit.gstyle"); } catch (const h::StyleError& error) {
            caught = true; check(error.code == code && error.file == "unit.gstyle" && error.at.line > 0 && error.at.column > 0, "Hybrid diagnostic mismatch");
        }
        check(caught && styles->revision() == 1 && styles->snapshot() == original, "Bad style replaced valid style");
    }
    std::string excessive_tokens = base;
    for (int index = 0; index < 2200; ++index) excessive_tokens += "a;";
    bool token_limit = false;
    try { styles->reload(excessive_tokens, "tokens.gstyle"); } catch (const h::StyleError& error) { token_limit = error.code == "E_STYLE_LIMIT"; }
    check(token_limit && styles->snapshot() == original, "Token limit failed to preserve valid style");
    auto view = h::settings_view(styles); check(!view.handle("settings.save").send(), "Unprepared Hybrid event accepted");
    const auto retained = view.frame(0, "initial"); const auto encoded = encode(retained); auto current = view.handle("settings.save");
    rejects([&] { (void)view.handle("settings.volume").send(true); });
    rejects([&] { (void)view.handle("settings.volume").send(std::int64_t(101)); });
    rejects([&] { view.mutate([](auto& model) { model.language = "unknown"; }); });
    rejects([&] { (void)view.handle("settings.username").send(std::string(1, static_cast<char>(0xff))); });
    check(view.model().volume == 50 && encode(view.record_prepared()) == encoded, "Bad model/input changed prepared view");
    styles->reload(base + "\n// same style 한글\n", "same.gstyle"); check(styles->revision() == 1 && current.send(), "Same style invalidated current event");
    view.frame(1, "save"); auto old = view.handle("settings.save"); styles->reload(replace(base, "margin: 24;", "margin: 32;"), "changed.gstyle");
    check(!old.send(), "Changed style accepted stale event"); rejects([&] { (void)view.record_prepared(); }); view.frame(2, "style");
    check(view.handle("settings.save").send() && view.model().saves == 2 && encode(retained) == encoded, "Reload corrupted live state or retained frame");
    view.frame(3, "saved"); auto moved_handle = view.handle("settings.save"); auto moved = std::move(view);
    check(moved_handle.send(), "Moving Hybrid View invalidated owner"); rejects([&] { (void)view.model(); });
    auto expired = moved.handle("settings.save");
    { auto temporary = h::settings_view(styles); temporary.frame(0, "initial"); expired = temporary.handle("settings.save"); }
    check(!expired.send(), "Hybrid event retained destroyed owner");
    auto disabled = h::settings_view(styles); disabled.frame(0, "initial");
    check(disabled.handle("settings.username").send(std::string{}), "Hybrid username input failed"); disabled.frame(1, "invalid");
    check(!disabled.handle("settings.save").send() && disabled.model().saves == 0, "Disabled Hybrid Save changed model");
    h::Settings maximum; maximum.saves = std::numeric_limits<int>::max(); h::View<h::Settings> overflow(maximum, styles, h::settings_description);
    const auto maximum_frame = encode(overflow.frame(0, "maximum")); rejects([&] { (void)overflow.handle("settings.save").send(); });
    check(encode(overflow.record_prepared()) == maximum_frame, "Overflow mutated Hybrid state");
    bool bad_description = false;
    h::View<h::Settings> staged(h::Settings{}, styles, [&](const auto& model, const auto& sheet) {
        auto description = h::settings_description(model, sheet); if (bad_description) description.widgets.push_back(description.widgets[0]); return description;
    });
    const auto good = encode(staged.frame(0, "good")); auto good_handle = staged.handle("settings.save"); bad_description = true;
    rejects([&] { staged.prepare(1, "bad"); }); check(encode(staged.record_prepared()) == good && good_handle.send(), "Failed composition replaced frame/event");
    auto dashboard = h::dashboard_view(styles); dashboard.frame(0, "loading"); rejects([&] { dashboard.mutate([](auto& model) { model.cards.push_back(model.cards[0]); }); });
    std::cout << "Hybrid parser/required keys/ranges/UTF-8/transactional reload, typed state, handles, ownership and staged composition contracts passed\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
