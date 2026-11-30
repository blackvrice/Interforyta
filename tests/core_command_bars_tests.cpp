#include <graphics-ui/core/command_bars.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

using namespace graphics_ui::core;

int g_failures = 0;

void check(bool condition, const char* expr, int line) {
    if (!condition) {
        std::cerr << "FAIL [line " << line << "]: " << expr << '\n';
        ++g_failures;
    }
}

#define CHECK(...) check(static_cast<bool>(__VA_ARGS__), #__VA_ARGS__, __LINE__)

void testCommandRegistryAndToolbarOverflow() {
    auto reg_created = CommandRegistry::create();
    CHECK(reg_created.has_value());
    auto& reg = *reg_created.value();

    // 부정 등록 거부
    CHECK(!reg.registerCommand({0, "zero", std::nullopt, true, false, false}).has_value());
    CHECK(!reg.registerCommand({1, "bad_check", std::nullopt, true, false, true}).has_value());

    int save_calls = 0;
    int bold_calls = 0;
    bool last_bold_checked = false;

    CHECK(reg.registerCommand(
        {1, "Save", KeyChord{keyCode(LogicalKey::s), KeyModifiers::control}, true, false, false},
        [&](CommandId, bool) { ++save_calls; }).has_value());
    CHECK(reg.registerCommand(
        {2, "Undo", KeyChord{keyCode(LogicalKey::z), KeyModifiers::control}, false, false, false},
        [&](CommandId, bool) { ++save_calls; }).has_value());
    CHECK(reg.registerCommand(
        {3, "Bold", KeyChord{keyCode(LogicalKey::b), KeyModifiers::control}, true, true, false},
        [&](CommandId, bool c) {
            ++bold_calls;
            last_bold_checked = c;
        }).has_value());
    CHECK(reg.registerCommand({4, "Italic", std::nullopt, true, true, false}).has_value());
    CHECK(!reg.registerCommand({1, "Dup", std::nullopt, true, false, false}).has_value());

    // 비활성 커맨드는 invoke / dispatchShortcut 모두 무시
    auto inv_disabled = reg.invoke(2);
    CHECK(inv_disabled.has_value() && !*inv_disabled);
    auto sc_disabled = reg.dispatchShortcut(KeyAction::down, KeyChord{keyCode(LogicalKey::z), KeyModifiers::control});
    CHECK(sc_disabled.has_value() && !sc_disabled->has_value());
    CHECK(save_calls == 0);

    // Toolbar 구성 및 넓은 창 / 좁은 창 overflow
    const std::array<ToolbarItemSpec, 5> items{{
        {1, 70.0, false},
        {2, 70.0, false},
        {0, 8.0, true},
        {3, 70.0, false},
        {4, 70.0, false},
    }};
    auto tb_created = ToolbarModel::create(items, 4.0);
    CHECK(tb_created.has_value());
    auto& tb = *tb_created.value();

    auto wide = tb.arrange({0, 0, 400, 36}, reg);
    CHECK(wide.has_value());
    CHECK(wide->visible_items.size() == 5);
    CHECK(wide->overflow_commands.empty());
    CHECK(!wide->overflow_button_bounds.has_value());
    CHECK(wide->visible_items[0].enabled && !wide->visible_items[1].enabled);

    // 좁은 창(190px): overflow_button=32 + gap=4 -> usable=154 -> 앞 2개(70+4+70=144)만 가시, separator 정리, 3/4 overflow
    auto narrow = tb.arrange({0, 0, 190, 36}, reg, 32.0);
    CHECK(narrow.has_value());
    CHECK(narrow->visible_items.size() == 2);
    CHECK(narrow->overflow_commands == std::vector<CommandId>{3, 4});
    CHECK(narrow->overflow_button_bounds.has_value());

    // 키보드 탐색: 비활성 커맨드(2)를 건너뛰고 1 -> 3 이동 후 Enter로 Bold 토글
    auto k1 = tb.handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::right), KeyModifiers::none}, reg);
    CHECK(k1.has_value() && k1->handled && k1->focused_command == std::optional<CommandId>{1});
    auto k2 = tb.handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::right), KeyModifiers::none}, reg);
    CHECK(k2.has_value() && k2->handled && k2->focused_command == std::optional<CommandId>{3});
    auto k3 = tb.handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::enter), KeyModifiers::none}, reg);
    CHECK(k3.has_value() && k3->handled && k3->invoked_command == std::optional<CommandId>{3});
    CHECK(bold_calls == 1 && last_bold_checked);
    CHECK(reg.find(3)->checked);
}

void testStatusBarAndRibbon() {
    const std::array<StatusSegmentSpec, 3> segs{{
        {1, "Ready", StatusAlignment::left, 60.0, 140.0, 10},
        {2, "UTF-8", StatusAlignment::right, 50.0, 80.0, 5},
        {3, "Ln 1, Col 1", StatusAlignment::right, 70.0, 120.0, 1},
    }};
    auto sb_created = StatusBarModel::create(segs, 8.0);
    CHECK(sb_created.has_value());
    auto& sb = *sb_created.value();

    CHECK(sb.setSegmentText(3, "Ln 42, Col 8").has_value());
    CHECK(!sb.setSegmentText(99, "bad").has_value());

    auto sb_wide = sb.arrange({0, 0, 500, 24});
    CHECK(sb_wide.has_value() && sb_wide->visible_segments.size() == 3 && sb_wide->hidden_segments.empty());

    // 좁은 창(130px): 우선순위 높은 1(min 60) + 2(min 50) + gap 8 = 118 유지, 낮은 우선순위 3(min 70) 숨김
    auto sb_narrow = sb.arrange({0, 0, 130, 24});
    CHECK(sb_narrow.has_value());
    CHECK(sb_narrow->visible_segments.size() == 2);
    CHECK(sb_narrow->hidden_segments == std::vector<std::uint32_t>{3});

    // Ribbon + 공유 CommandRegistry
    auto reg_created = CommandRegistry::create();
    CHECK(reg_created.has_value());
    auto& reg = *reg_created.value();
    int save_count = 0;
    CHECK(reg.registerCommand(
        {10, "Save", KeyChord{keyCode(LogicalKey::s), KeyModifiers::control}, true, false, false},
        [&](CommandId, bool) { ++save_count; }).has_value());
    CHECK(reg.registerCommand({11, "Build", std::nullopt, true, false, false}).has_value());
    CHECK(reg.registerCommand({12, "Run", std::nullopt, true, false, false}).has_value());
    CHECK(reg.registerCommand({13, "Debug", std::nullopt, true, false, false}).has_value());

    const std::array<RibbonTabSpec, 2> tabs{{
        {1, "Home", {
            {100, "File", {10, 11}, 70.0, 72.0},
            {101, "Run", {12, 13}, 70.0, 72.0},
        }},
        {2, "View", {
            {200, "Layout", {10}, 70.0, 72.0},
        }},
    }};
    auto rb_created = RibbonModel::create(tabs, 8.0);
    CHECK(rb_created.has_value());
    auto& rb = *rb_created.value();

    // 넓은 창(400px): 두 그룹 모두 펼침(140 + 8 + 140 = 288)
    auto rb_wide = rb.arrange({0, 0, 400, 96}, reg);
    CHECK(rb_wide.has_value() && rb_wide->groups.size() == 2 && rb_wide->overflow_groups.empty());
    CHECK(!rb_wide->groups[0].collapsed && !rb_wide->groups[1].collapsed);

    // 중간 창(240px): 오른쪽 그룹(101) 축소(140 + 8 + 72 = 220)
    auto rb_mid = rb.arrange({0, 0, 240, 96}, reg);
    CHECK(rb_mid.has_value() && rb_mid->groups.size() == 2 && rb_mid->overflow_groups.empty());
    CHECK(!rb_mid->groups[0].collapsed && rb_mid->groups[1].collapsed);

    // 아주 좁은 창(100px): 그룹 101 overflow
    auto rb_narrow = rb.arrange({0, 0, 100, 96}, reg);
    CHECK(rb_narrow.has_value() && rb_narrow->groups.size() == 1);
    CHECK(rb_narrow->overflow_groups == std::vector<std::uint32_t>{101});

    // 키보드 탭 전환 및 공유 단축키 실행
    auto rk1 = rb.handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::right), KeyModifiers::none}, reg);
    CHECK(rk1.has_value() && rk1->handled && rb.activeTab() == 2);
    auto rk2 = rb.handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::s), KeyModifiers::control}, reg);
    CHECK(rk2.has_value() && rk2->handled && rk2->invoked_command == std::optional<CommandId>{10} && save_count == 1);
}

} // namespace

int main() {
    testCommandRegistryAndToolbarOverflow();
    testStatusBarAndRibbon();
    if (g_failures > 0) {
        std::cerr << g_failures << " command bars contract checks failed\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
