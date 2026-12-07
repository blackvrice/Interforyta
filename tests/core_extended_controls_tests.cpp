#include <graphics-ui/core/extended_controls.hpp>
#include <graphics-ui/core/extended_layouts.hpp>

#include <cmath>
#include <iostream>
#include <limits>

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

void testExtendedControls() {
    using namespace graphics_ui::core;

    // 1) NumericUpDown
    NumericUpDownModel num(0.0, 10.0, 2.5, 1);
    num.increment();
    expect(std::fabs(num.value() - 2.5) < 1e-6 && num.formatText() == "2.5", "NumericUpDown increment & format");
    expect(static_cast<bool>(num.parseText("99.0")) && std::fabs(num.value() - 10.0) < 1e-6, "NumericUpDown clamps parsed value");
    expect(!num.parseText("abc"), "NumericUpDown rejects non-numeric text");
    expect(!num.setValue(std::numeric_limits<double>::quiet_NaN()), "NumericUpDown rejects NaN");

    // 2) RangeSlider
    RangeSliderModel range(0.0, 100.0, 20.0, 80.0);
    expect(static_cast<bool>(range.setLow(90.0)) && std::fabs(range.low() - 80.0) < 1e-6, "RangeSlider clamps low <= high");
    expect(!range.setRange(70.0, 30.0), "RangeSlider rejects inverted range");

    // 3) RadioGroup (비활성 건너뛰기)
    RadioGroupModel radio;
    radio.setOptions({{"a", "Alpha", true}, {"b", "Beta", false}, {"c", "Gamma", true}});
    expect(radio.selectedIndex() == 0, "RadioGroup selects first enabled option");
    expect(!radio.selectIndex(1), "RadioGroup rejects disabled option");
    expect(radio.moveSelection(+1) == 2, "RadioGroup skips disabled option on keyboard navigation");

    // 4) PasswordBox (그래핌 단위 마스킹 + 복사 차단)
    PasswordBoxModel pwd;
    expect(static_cast<bool>(pwd.setPassword("한글12")), "PasswordBox accepts UTF-8");
    expect(pwd.displayText() == "****" && !pwd.canCopyToClipboard(), "PasswordBox masks by grapheme count and blocks copy");
    pwd.setRevealed(true);
    expect(pwd.displayText() == "한글12", "PasswordBox reveals when toggled");

    // 5) Accordion & Spinner
    AccordionModel acc(false);
    acc.setSections({{"s1", "General", true}, {"s2", "Advanced", false}});
    expect(static_cast<bool>(acc.toggleSection(1)) && !acc.sections()[0].expanded && acc.sections()[1].expanded,
           "Single-expand Accordion collapses previous section");
    SpinnerModel spin;
    spin.tick(500.0);
    expect(spin.angleDegrees() > 0.0, "Spinner advances angle");

    // 6) ComboBox / Calendar / ColorPicker / FontPicker / Breadcrumb
    ComboBoxModel combo;
    combo.setItems({"Windows D3D12", "Linux Vulkan", "macOS Metal"});
    expect(combo.filterIndices("vul").size() == 1, "ComboBox case-insensitive filter");
    expect(static_cast<bool>(combo.selectIndex(1)) && combo.selectedText() == "Linux Vulkan", "ComboBox selectIndex");

    CalendarModel cal;
    expect(isLeapYear(2024) && !isLeapYear(2026) && daysInMonth(2024, 2) == 29, "Leap year calendar logic");
    expect(!cal.setDateTime({2026, 2, 29, 10, 0, 0}), "Invalid Feb 29 on non-leap year rejected");
    expect(static_cast<bool>(cal.setDateTime({2026, 1, 31, 9, 30, 0})), "Valid Jan 31 accepted");
    cal.nextMonth();
    expect(cal.value().month == 2 && cal.value().day == 28, "nextMonth clamps Jan 31 to Feb 28");
    expect(formatIsoDateTime(cal.value()) == "2026-02-28 09:30:00", "ISO DateTime format exact");

    auto parsed_hex = parseHexColor("#6750A4");
    expect(parsed_hex && formatHexColor(parsed_hex.value()) == "#6750A4", "ColorPicker hex roundtrip");
    const auto hsv = rgbToHsv(parsed_hex.value());
    const auto back_rgb = hsvToRgb(hsv);
    expect(std::abs(int(back_rgb.red) - int(parsed_hex.value().red)) <= 1 &&
               std::abs(int(back_rgb.green) - int(parsed_hex.value().green)) <= 1 &&
               std::abs(int(back_rgb.blue) - int(parsed_hex.value().blue)) <= 1,
           "RGB <-> HSV roundtrip within 1 LSB");
    expect(!parseHexColor("#GGGGGG"), "Invalid hex rejected");

    FontPickerModel font_picker;
    font_picker.setAvailableFamilies({"Segoe UI", "Cascadia Code", "Malgun Gothic"});
    expect(font_picker.filterFamilies("code").size() == 1, "FontPicker family filter");
    expect(static_cast<bool>(font_picker.selectFont({"Cascadia Code", 13.0, 400, false})), "FontPicker selectFont");

    BreadcrumbModel crumb;
    crumb.push({"root", "Workspace"});
    crumb.push({"src", "src"});
    crumb.push({"core", "core"});
    expect(static_cast<bool>(crumb.navigateToIndex(1)) && crumb.segments().size() == 2, "Breadcrumb truncates to target");

    // 7) CommandPalette / ToastNotificationManager / Drawer / Wizard
    CommandPaletteModel palette;
    palette.setCommands({
        {"theme.dark", "Switch to Dark Theme", "Theme", "Ctrl+K T", true},
        {"file.save", "Save Document", "File", "Ctrl+S", true},
        {"hidden.cmd", "Disabled Command", "File", "", false},
    });
    auto hits = palette.search("save");
    expect(hits.size() == 1 && hits[0].id == "file.save", "CommandPalette filters enabled commands");

    ToastNotificationManager toasts(2);
    toasts.push(ToastSeverity::info, "T1", "Body 1", 1000);
    const auto t2 = toasts.push(ToastSeverity::success, "T2", "Body 2", 3000);
    toasts.push(ToastSeverity::warning, "T3", "Body 3", 5000);
    expect(toasts.activeToasts().size() == 2 && toasts.activeToasts()[0].id == t2, "Toast enforces max_visible eviction");
    toasts.tick(3500);
    expect(toasts.activeToasts().size() == 1, "Toast expires items by TTL");

    DrawerModel drawer(DrawerPlacement::left, 300.0);
    drawer.setOpen(true);
    expect(drawer.isOpen() && drawer.extent() == 300.0, "Drawer open state");

    bool step0_valid = false;
    WizardModel wizard;
    wizard.setSteps({
        {"step1", "License", [&]() { return step0_valid; }},
        {"step2", "Install", {}},
    });
    expect(!wizard.next(), "Wizard blocks next when step validation fails");
    step0_valid = true;
    expect(static_cast<bool>(wizard.next()) && wizard.currentStepIndex() == 1, "Wizard advances when valid");
    expect(static_cast<bool>(wizard.finish()) && wizard.isFinished(), "Wizard finishes on final step");
}

void testExtendedLayouts() {
    using namespace graphics_ui::core;

    // 1) WrapPanel (3개 중 3번째가 다음 줄로 자동 줄바꿈)
    LayoutSize items[] = {{100, 30}, {100, 30}, {100, 40}};
    auto wrap = computeWrapPanelLayout(LayoutRect{0, 0, 220, 200}, items, WrapPanelOptions{WrapOrientation::horizontal, 8.0, 10.0, {}});
    expect(static_cast<bool>(wrap) && wrap.value().item_bounds.size() == 3, "WrapPanel laid out 3 items");
    if (wrap) {
        expect(std::fabs(wrap.value().item_bounds[0].y - 0.0) < 1e-6 &&
                   std::fabs(wrap.value().item_bounds[2].y - 40.0) < 1e-6 &&
                   std::fabs(wrap.value().item_bounds[2].x - 0.0) < 1e-6,
               "WrapPanel wraps 3rd item onto second line");
    }

    // 2) UniformGrid (2x2 균등 셀)
    auto grid = computeUniformGridLayout(LayoutRect{0, 0, 208, 108}, 4, UniformGridOptions{2, 0, 8.0, 8.0, {}});
    expect(static_cast<bool>(grid) && grid.value().item_bounds.size() == 4 &&
               std::fabs(grid.value().item_bounds[0].width - 100.0) < 1e-6 &&
               std::fabs(grid.value().item_bounds[3].x - 108.0) < 1e-6,
           "UniformGrid computes equal cell sizes");

    // 3) SplitView (inline vs overlay)
    auto split_inline = computeSplitViewLayout(LayoutRect{0, 0, 800, 600}, SplitViewOptions{SplitViewDisplayMode::inline_pane, true, 240.0, 48.0, false});
    expect(static_cast<bool>(split_inline) && std::fabs(split_inline.value().content_bounds.width - 560.0) < 1e-6,
           "SplitView inline shifts and shrinks content");
    auto split_overlay = computeSplitViewLayout(LayoutRect{0, 0, 800, 600}, SplitViewOptions{SplitViewDisplayMode::overlay, true, 240.0, 48.0, false});
    expect(static_cast<bool>(split_overlay) && std::fabs(split_overlay.value().content_bounds.width - 800.0) < 1e-6,
           "SplitView overlay preserves full content width");

    // 4) AbsoluteLayout + 16:9 AspectRatio
    AbsoluteLayoutItem abs_items[] = {{10, 20, 320, 320, 16.0 / 9.0}};
    auto abs_res = computeAbsoluteLayout(LayoutRect{0, 0, 640, 480}, abs_items);
    expect(static_cast<bool>(abs_res) && abs_res.value().item_bounds.size() == 1 &&
               std::fabs(abs_res.value().item_bounds[0].height - 180.0) < 1e-6,
           "AbsoluteLayout enforces 16:9 aspect ratio");
}

} // namespace

int main() {
    testExtendedControls();
    testExtendedLayouts();
    if (g_failures == 0) {
        std::cout << "core_extended_controls_contracts PASS (16 extended controls + 4 extended layouts)\n";
        return 0;
    }
    std::cerr << "core_extended_controls_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}
