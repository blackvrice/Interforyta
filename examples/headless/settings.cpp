#include "name_composition.hpp"
#include "settings_theme_draft.hpp"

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
    checked(settings.input().setFocus(settings.handle(Control::volume)), "focus volume");
    require(settings.keyEvent({KeyAction::down, {right_key}}) && settings.click(Control::notifications) &&
            settings.click(Control::language) && settings.keyEvent({KeyAction::down, {down_key}}) &&
            settings.keyEvent({KeyAction::down, {enter_key}}) && settings.click(Control::username),
            "An edit control did not consume its input");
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
        require(checked(settings.input().focus(), "read disabled Save focus") == name &&
                !settings.keyEvent({KeyAction::down, {enter_key}}) &&
                !settings.click(Control::save) && settings.saveCount() == 2,
                "Disabled Save retained focus or allowed activation");
        checked(settings.input().setFocus(settings.handle(Control::volume)), "focus remounted volume");
        require(settings.keyEvent({KeyAction::down, {right_key}}) && settings.volume() == 75,
                "Remount discarded a retained input binding");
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

void verifyThemePreview() {
    Settings settings;
    settings.captureLayoutDiagnostics(true);
    settings.render(340);
    settings.editName("Theme draft");
    const auto name = settings.handle(Control::username), save = settings.handle(Control::save);
    checked(settings.selectName(checked(settings.beginNameInput(), "find theme preview edit session").value(), {1, 5}),
        "select text before preview");
    const auto selection = settings.nameSelection();
    checked(settings.performSemanticAction(settings.handle(Control::volume), SemanticAction::set_number, 75.0), "set preview volume");
    settings.render(340);
    const auto getColor = [&] { return settings.styleFrame().find(settings.handle(Control::root))->properties.fill; };
    const auto base_style = settings.editableTheme();
    std::vector<std::string> values;
    for (const auto& token : base_style.tokens) values.push_back(formatThemeToken(token));
    const auto slot = [&](std::string_view field) {
        return std::ranges::find(base_style.tokens, field, &ThemeToken::name) - base_style.tokens.begin();
    };
    const auto original = settings.frame().boxes().data();
    values[slot("background")] = "#2a7049";
    require(applyThemeDraft(settings, values).has_value(), "Apply a valid theme color");
    settings.render(340);
    require(getColor() == RenderColor{42, 112, 73} && settings.frame().boxes().data() == original &&
        !settings.lastLayoutUpdate().rebuild(), "A color edit rebuilt layout or failed to repaint");
    const auto color_only = settings.displayList().commands();
    const std::vector<RenderCommand> last_valid(color_only.begin(), color_only.end());
    const auto revision = settings.styleFrame().themeRevision();
    const auto original_bounds = settings.frame().boxes().front().bounds;

    values[slot("background")] = "#12345Z";
    values[slot("panel.padding")] = "18 16 18 16";
    const auto invalid = applyThemeDraft(settings, values);
    require(!invalid && invalid.error().field == "background", "Invalid color produced no field diagnostic");
    auto bad_rule = settings.editableTheme();
    bad_rule.rules.front().patch.fill = StyleTokenRef<RenderColor>{"missing.palette"};
    const auto invalid_rule = settings.reloadThemePreview(std::move(bad_rule));
    require(!invalid_rule && invalid_rule.error().code == StyleErrorCode::unknown_token &&
        invalid_rule.error().name == "missing.palette", "Invalid style references escaped the style engine");
    settings.render(340);
    require(settings.styleFrame().themeRevision() == revision && settings.frame().boxes().front().bounds == original_bounds &&
        std::ranges::equal(settings.displayList().commands(), last_valid), "A rejected theme partially mutated the last valid preview");

    values[slot("background")] = "#304860";
    values[slot("body.font")] = "10000";
    const auto invalid_font = applyThemeDraft(settings, values);
    require(!invalid_font && invalid_font.error().field == "body.font", "An unrenderable font size did not name its field");
    values[slot("body.font")] = "15";
    require(applyThemeDraft(settings, values).has_value(), "Repair the Settings theme draft");
    settings.render(340);
    require(getColor() == RenderColor{48, 72, 96} && settings.lastLayoutUpdate().style &&
        settings.frame().boxes().front().bounds.height > original_bounds.height &&
        settings.styleFrame().find(name)->properties.font.em_size == 15, "Valid padding and font did not update live layout");
    checked(settings.performSemanticAction(settings.handle(Control::dark), SemanticAction::toggle), "open light theme");
    settings.render(340);
    require(getColor() == RenderColor{242, 245, 252}, "A dark edit leaked into the light variant");
    checked(settings.performSemanticAction(settings.handle(Control::dark), SemanticAction::toggle), "return to dark theme");
    settings.render(340);
    require(getColor() == RenderColor{48, 72, 96} && settings.reloadThemePreview(std::nullopt).has_value(), "Dark preview or reset was lost");
    settings.render(340);
    require(getColor() == RenderColor{24, 32, 48} && settings.frame().boxes().front().bounds == original_bounds &&
        settings.handle(Control::username) == name && settings.handle(Control::save) == save && settings.saveSubscribed() &&
        settings.name() == "Theme draft" && settings.volume() == 75 && settings.nameSelection() == selection &&
        checked(settings.input().focus(), "read focus after preview") == name, "Reload or reset changed live Settings state");
    settings.close();
    std::cout << "{\"theme_preview\":\"passed\",\"invalid_draft_preserved_frame\":true,\"invalid_rule_preserved_theme\":true,"
              << "\"separate_variants\":true,\"application_state_retained\":true}\n";
}

void verifyValueControls() {
    Settings settings;
    settings.render(340);
    const auto track = settings.point(Control::volume);
    require(settings.pointer(PointerAction::down, track) && settings.volume() == 0 &&
            settings.pointer(PointerAction::move, {track.x + 140, track.y}) && settings.volume() == 100 &&
            settings.pointer(PointerAction::up, {track.x + 90, track.y}) && settings.volume() == 75,
            "Settings volume did not track a captured pointer");
    require(settings.click(Control::language), "Settings language list did not open");
    settings.render(340);
    require(settings.frame().boxes().front().bounds.height == 290,
            "Language options did not take part in layout");
    const auto header = settings.point(Control::language);
    const LayoutPoint korean_row{header.x, header.y + 2 * combo_row_height};
    require(settings.pointer(PointerAction::down, korean_row) && settings.pointer(PointerAction::up, korean_row),
            "Language option pointer input was not handled");
    settings.render(340);
    require(settings.frame().boxes().front().bounds.height == 218 &&
            std::ranges::any_of(settings.displayList().commands(), [](const auto& command) {
                const auto* label = std::get_if<DrawText>(&command);
                return label && label->utf8 == "Language: 한국어";
            }), "Language selection did not update the rendered label");
    require(settings.click(Control::username), "Settings name input did not focus");
    const auto session = checked(settings.beginNameInput(), "read Settings edit session").value();
    require(settings.commitName(session, "invalid\nname") == std::unexpected(ErrorCode::invalid_argument) &&
            settings.name() == "Guest" && settings.commitName(session, "홍길동").has_value() &&
            settings.name() == "홍길동", "Settings name validation did not preserve the accepted value");
    require(settings.click(Control::notifications) &&
            settings.commitName(session, "stale") == std::unexpected(ErrorCode::stale_handle) &&
            settings.name() == "홍길동", "Settings accepted input from a retired name session");
    settings.close();
}

void verifyEditing() {
    Settings settings;
    std::string clipboard;
    settings.setNameClipboard({{}, [&]() -> Result<std::string> { return clipboard; },
        [&](std::string_view value) -> Result<void> { clipboard = value; return {}; }});
    settings.render(340);
    const std::string decomposed = "e\xcc\x81";
    const std::string emoji = "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x92\xbb";
    const auto key = [&](KeyCode code, KeyModifiers mods = KeyModifiers::none) {
        return settings.keyEvent({KeyAction::down, {code, mods}});
    };
    settings.editName(decomposed + emoji);
    require(key(home_key) && key(right_key, KeyModifiers::shift) && settings.nameSelection() == TextSelection{0, 3} &&
            key('C', KeyModifiers::control) && clipboard == decomposed && key(delete_key) && settings.name() == emoji,
            "Settings input failed to select, copy or delete the combining grapheme");
    require(key('V', KeyModifiers::control) && settings.name() == decomposed + emoji &&
            key(end_key) && key(backspace_key) && settings.name() == decomposed,
            "Settings input failed to paste and delete the emoji grapheme");
    require(key('Z', KeyModifiers::control) && settings.name() == decomposed + emoji &&
            key('Y', KeyModifiers::control) && settings.name() == decomposed,
            "Settings undo or redo did not update its StateStore");
    require(key('A', KeyModifiers::control) && key('X', KeyModifiers::control) &&
            settings.name().empty() && !settings.saveWithShortcut() && clipboard == decomposed, "Cut did not disable Save");
    require(key('Z', KeyModifiers::control) && settings.name() == decomposed &&
            settings.nameSelection() == TextSelection{0, 3} && settings.saveWithShortcut() && settings.saveCount() == 1,
            "Undo did not restore text, selection and Save eligibility");
    clipboard = std::string(33, 'a');
    require(key('V', KeyModifiers::control) && settings.name() == decomposed && settings.nameSelection() == TextSelection{0, 3},
            "Rejected paste changed the selection or domain value");
    settings.close();
    std::cout << "{\"settings_editing\":\"passed\",\"clipboard\":\"in_memory\",\"saved\":1}\n";
}
void verifyComposition() {
    Settings settings;
    NameCompositionSession composition;
    settings.editName("e\xcc\x81🙂G");
    const auto session = checked(settings.beginNameInput(), "read composition test focus").value();
    const auto boundaries = checked(textBoundaries(settings.name()), "read UTF boundaries");
    require(utf16ToByte(boundaries, 2) == 3 && !utf16ToByte(boundaries, 3) && utf16ToByte(boundaries, 4) == 7 &&
            byteToUtf16(boundaries, 7) == 4 && !byteToUtf16(boundaries, 6), "surrogate pair conversion failed");
    checked(settings.selectName(session, {7, 8}), "select original text");
    composition.start(settings);
    require(composition.update(settings, "한", {3, 3}, TextSelection{0, 1}) ==
            std::unexpected(ErrorCode::invalid_argument) && !composition.preview(), "accepted a split grapheme replacement");
    require(checked(composition.update(settings, "한", {0, 3}, TextSelection{0, 3}), "apply preview") &&
            composition.preview()->text == "한🙂G" && composition.markedBytes() == TextSelection{0, 3} &&
            settings.name() == "e\xcc\x81🙂G" && settings.nameSelection() == TextSelection{7, 8}, "preview published model state");
    const std::array<TextFeedbackSpan, 3> feedback{{{0, 1, TextFeedbackStyle::underline},
        {1, 3, TextFeedbackStyle::highlight}, {3, 6, TextFeedbackStyle::secondary}}};
    require(checked(composition.update(settings, "A\xcc\x81漢", {6, 6}, TextSelection{0, 3}, feedback),
                    "apply styled preview") &&
        composition.preview()->feedback == std::vector<TextFeedbackSpan>{
            {0, 3, TextFeedbackStyle::underline | TextFeedbackStyle::highlight},
            {3, 6, TextFeedbackStyle::secondary}} &&
        settings.name() == "e\xcc\x81🙂G", "Feedback did not project to complete graphemes");
    const auto stored_feedback = composition.preview()->feedback;
    require(composition.update(settings, "A\xcc\x81漢", {6, 6}, TextSelection{0, 3},
        std::array{TextFeedbackSpan{1, 2, TextFeedbackStyle::underline}}) == std::unexpected(ErrorCode::invalid_argument) &&
        composition.preview()->feedback == stored_feedback, "Rejected feedback changed preview");
    // A deterministic range-geometry oracle; the production Settings path
    // supplies shaped rectangles through the same DecorateName callback.
    const auto decorate = [](const DrawText& draw, TextSelection range) {
        const auto first = std::min(range.anchor, range.caret), past = std::max(range.anchor, range.caret);
        NameDecoration result;
        if (first != past) result.selection.push_back({{draw.bounds.x + 4.0 * first, draw.bounds.y,
            4.0 * (past - first), 8}, {50, 130, 216, 140}});
        result.caret = {{draw.bounds.x + 4.0 * range.caret, draw.bounds.y, 2, 8}, draw.color};
        return result;
    };
    settings.render(340, {}, decorate, composition.preview());
    MockRenderer renderer;
    checked(renderer.replay(settings.displayList()), "replay styled Settings preview");
    const auto draws = renderer.recording()->draws();
    const auto label = std::ranges::find_if(draws, [](const RecordedDraw& item) {
        const auto* text = std::get_if<DrawText>(&item.command);
        return text && text->utf8 == "Name: A\xcc\x81漢🙂G";
    });
    require(label != draws.end(), "Styled preview text missing");
    const auto& text = std::get<DrawText>(label->command);
    const std::array<FillRect, 3> expected{{
        {{text.bounds.x, text.bounds.y, 12, 8}, {50, 130, 216, 140}},
        {{text.bounds.x, text.bounds.y + 6.5, 12, 1.5}, text.color},
        {{text.bounds.x + 12, text.bounds.y + 5.5, 12, 2.5}, text.color},
    }};
    for (const auto& fill : expected)
        require(std::ranges::any_of(draws.begin(), label, [&](const RecordedDraw& item) {
            const auto* rect = std::get_if<FillRect>(&item.command);
            return rect && *rect == fill;
        }), "Styled feedback background/underline missing before text");
    require(checked(composition.update(settings, "한", {0, 3}, TextSelection{0, 3}), "restore plain preview") &&
        composition.preview()->feedback.empty(), "Plain Preview retained old feedback");
    require(checked(composition.commit(settings, "漢"), "commit composition") && settings.name() == "漢🙂G" &&
            settings.nameSelection() == TextSelection{3, 3} && !composition.preview(), "explicit replacement did not commit");
    require(checked(settings.editName(session, {TextEditAction::undo}), "undo replacement") &&
            settings.name() == "e\xcc\x81🙂G" && settings.nameSelection() == TextSelection{7, 8}, "undo lost original selection");
    composition.start(settings);
    require(checked(composition.update(settings, "日", {3, 3}), "show next preview"), "next preview was not applied");
    checked(settings.input().setFocus(std::nullopt), "blur composition control");
    checked(settings.input().setFocus(settings.handle(Control::username)), "refocus composition control");
    require(composition.commit(settings, " stale") == std::unexpected(ErrorCode::stale_handle) &&
            !composition.preview() && settings.name() == "e\xcc\x81🙂G", "retired session committed across focus changes");
    settings.close();
    std::cout << "Settings composition contracts passed; feedback_projection=pass feedback_draw_rects=3 legacy_preview=pass\n";
}

void verifyAccessibility() {
    Settings settings;
    settings.render(320, 210);
    const auto root = settings.handle(Control::root);
    const auto name = settings.handle(Control::username);
    const auto old_save = settings.handle(Control::save);
    auto nodes = settings.semantics();
    require(nodes.size() == 9 && nodes.front().target == root && !nodes.front().parent &&
            std::ranges::all_of(std::span(nodes).subspan(1), [&](const auto& node) { return node.parent == root; }),
            "Settings accessibility hierarchy exposed layout-only containers or omitted controls");
    const auto lookup = [&](Control control) -> const SemanticNode& {
        const auto found = std::ranges::find(nodes, control, &SemanticNode::control);
        require(found != nodes.end(), "Settings accessibility element absent");
        return *found;
    };
    require(lookup(Control::username).role == SemanticRole::edit && lookup(Control::username).name == "Name" &&
            lookup(Control::username).value == SemanticValue{"Guest"} && lookup(Control::save).focusable,
            "Settings accessibility name, role, value or focus eligibility mismatch");
    const auto volume = settings.handle(Control::volume);
    require(checked(settings.input().moveFocus(FocusDirection::forward), "Tab from start") == volume &&
            checked(settings.input().moveFocus(FocusDirection::forward), "Tab to notifications") == settings.handle(Control::notifications) &&
            checked(settings.input().moveFocus(FocusDirection::backward), "Shift+Tab to volume") == volume,
            "Settings keyboard navigation did not follow semantics order");
    checked(settings.performSemanticAction(name, SemanticAction::set_text, std::string("한🙂")), "set accessible text without focus");
    require(settings.name() == "한🙂" && checked(settings.input().focus(), "read unaffected focus") == volume &&
            settings.performSemanticAction(name, SemanticAction::set_text, std::string("bad\nname")) ==
                std::unexpected(ErrorCode::invalid_argument) && settings.name() == "한🙂", "Setting an accessible value moved focus or accepted invalid data");
    checked(settings.performSemanticAction(name, SemanticAction::focus), "focus accessible text");
    require(settings.keyEvent({KeyAction::down, {'Z', KeyModifiers::control}}) && settings.name() == "Guest", "Accessible value did not join undo history");
    checked(settings.performSemanticAction(name, SemanticAction::set_text, std::string{}), "clear accessible text");
    nodes = settings.semantics();
    require(lookup(Control::username).focused && !lookup(Control::save).enabled && !lookup(Control::save).focusable &&
            !settings.performSemanticAction(old_save, SemanticAction::invoke) && settings.saveCount() == 0,
            "Disabled Save remained accessible for activation or focus");
    checked(settings.performSemanticAction(name, SemanticAction::set_text, std::string("Restored")), "restore accessible value");
    checked(settings.performSemanticAction(settings.handle(Control::dark), SemanticAction::toggle), "toggle theme");
    checked(settings.performSemanticAction(volume, SemanticAction::set_number, 75.0), "set accessible range");
    require(!settings.performSemanticAction(volume, SemanticAction::set_number, 75.5) && settings.volume() == 75 && !settings.dark(),
            "Accessible slider range or toggle did not match the domain state");
    settings.mount(false);
    require(std::ranges::none_of(settings.semantics(), [&](const auto& node) { return node.target == old_save; }), "Removed button remained accessible");
    settings.mount(true);
    require(settings.performSemanticAction(old_save, SemanticAction::invoke) == std::unexpected(ErrorCode::stale_handle),
            "Retired button identity invoked a remounted control");
    checked(settings.performSemanticAction(settings.handle(Control::save), SemanticAction::invoke), "invoke remounted Save");
    require(settings.saveCount() == 1, "Accessible invocation did not share Save state");
    settings.close();
    std::cout << "Settings accessibility contracts passed\n";
}
void verifyLayoutReuse() {
    Settings fresh, cached;
    cached.enableLayoutReuse(true);
    SettingsFrameTiming timing;
    const auto render = [&](double width) {
        fresh.render(width);
        cached.render(width, {}, {}, nullptr, &timing);
        require(std::ranges::equal(fresh.displayList().commands(), cached.displayList().commands()), "Saved layout changed Settings paint");
        const auto a = fresh.frame().boxes(), b = cached.frame().boxes();
        require(a.size() == b.size(), "Saved layout changed visible boxes");
        for (std::size_t i = 0; i < a.size(); ++i)
            require(a[i].bounds == b[i].bounds && a[i].parent_index == b[i].parent_index, "Saved layout changed bounds or ancestry");
        require(cached.layoutCacheEntries() <= 2, "Settings layout working set exceeded two entries");
    };
    const auto toggle = [&] { require(fresh.click(Control::language) && cached.click(Control::language), "Could not toggle both popups"); };
    render(340);
    require(!timing.layout_cache_hit, "Initial layout was not cold");
    toggle(); render(340); require(!timing.layout_cache_hit, "First popup layout was not cold");
    toggle(); render(340); require(timing.layout_cache_hit, "Closed layout did not reuse exact descriptors");
    for (unsigned i = 0; i < 8; ++i) { toggle(); render(340); require(timing.layout_cache_hit, "Alternating layout missed its bounded cache"); }
    auto theme = fresh.editableTheme();
    std::ranges::find(theme.tokens, "panel.padding", &ThemeToken::name)->value = LayoutInsets{18, 16, 18, 16};
    require(fresh.reloadThemePreview(theme).has_value() && cached.reloadThemePreview(theme).has_value(), "Could not change the layout style");
    render(340); require(!timing.layout_cache_hit, "Changed layout style used stale bounds");
    render(260); require(!timing.layout_cache_hit, "Different viewport used stale layout");
    fresh.mount(false); cached.mount(false); render(260); require(!timing.layout_cache_hit, "Changed tree used stale layout");
    fresh.mount(true); cached.mount(true); render(260); require(!timing.layout_cache_hit, "Remounted tree used retired identities");
    fresh.captureLayoutDiagnostics(true); cached.captureLayoutDiagnostics(true);
    toggle(); render(260); require(!timing.layout_cache_hit && cached.layoutDiagnostics(), "Inspector layout diagnostics were bypassed");
    cached.enableLayoutReuse(false);
    require(cached.layoutCacheEntries() == 0, "Disabled Settings layout kept cached entries");
    fresh.close(); cached.close();
    std::cout << "{\"settings_layout_reuse\":\"passed\",\"slots\":2,\"alternating\":8,\"style_tree_resize_diagnostics\":true}\n";
}
} // namespace

int main(int argc, char* argv[]) {
    try {
        std::cout.imbue(std::locale::classic());
        if (argc == 1) showSettings();
        else if (argc == 2 && std::string_view(argv[1]) == "--verify-lifetimes") verifyLifetimes();
        else if (argc == 2 && std::string_view(argv[1]) == "--verify-style") verifyStyles();
        else if (argc == 2 && std::string_view(argv[1]) == "--verify-theme-preview") verifyThemePreview();
        else if (argc == 2 && std::string_view(argv[1]) == "--verify-values") verifyValueControls();
        else if (argc == 2 && std::string_view(argv[1]) == "--verify-editing") verifyEditing();
        else if (argc == 2 && std::string_view(argv[1]) == "--verify-composition") verifyComposition();
        else if (argc == 2 && std::string_view(argv[1]) == "--verify-accessibility") verifyAccessibility();
        else if (argc == 2 && std::string_view(argv[1]) == "--verify-layout-reuse") verifyLayoutReuse();
        else throw std::runtime_error("Usage: gui_core_settings [--verify-lifetimes|--verify-style|--verify-theme-preview|--verify-values|--verify-editing|--verify-composition|--verify-accessibility]");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
