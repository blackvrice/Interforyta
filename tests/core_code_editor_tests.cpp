#include <graphics-ui/core/code_editor.hpp>

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>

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

void testCaretSelectionClipboardAndUndo() {
    auto created = CodeEditorModel::create("a\xed\x95\x9c" "b\n12345\nxy");
    CHECK(created.has_value());
    auto& ed = *created.value();
    CHECK(ed.document().lineCount() == 3);

    // UTF-8 중간 바이트(한글 '\xed\x95\x9c'의 2번째 바이트 = 오프셋 2) 거부
    CHECK(!ed.setSelection(2, 2).has_value());
    CHECK(!ed.setSelection(0, 999).has_value());

    // 그래핌 단위 이동: 0 -> 1('a') -> 4('한') -> 5('b')
    CHECK(ed.moveCaret(CodeEditorMove::right).has_value());
    CHECK(ed.selection().active_byte == 1);
    CHECK(ed.moveCaret(CodeEditorMove::right).has_value());
    CHECK(ed.selection().active_byte == 4);
    CHECK(ed.moveCaret(CodeEditorMove::right, true).has_value());
    CHECK(ed.selection().anchor_byte == 4 && ed.selection().active_byte == 5);

    // copy / cut / paste / undo / redo
    auto copied = ed.copy();
    CHECK(copied.has_value() && *copied == "b");
    auto cut_text = ed.cut();
    CHECK(cut_text.has_value() && *cut_text == "b");
    CHECK(ed.document().lineText(0) == std::string("a\xed\x95\x9c"));

    // 잘못된 UTF-8 붙여넣기 거부 시 상태 불변
    const auto rev_before = ed.revision();
    CHECK(!ed.paste(std::string_view("\xFF\xFE", 2)).has_value());
    CHECK(ed.revision() == rev_before);

    CHECK(ed.paste("Z").has_value());
    CHECK(ed.document().lineText(0) == std::string("a\xed\x95\x9c" "Z"));

    auto u1 = ed.undo();
    CHECK(u1.has_value() && *u1);
    CHECK(ed.document().lineText(0) == std::string("a\xed\x95\x9c"));
    auto r1 = ed.redo();
    CHECK(r1.has_value() && *r1);
    CHECK(ed.document().lineText(0) == std::string("a\xed\x95\x9c" "Z"));

    // preferred column 유지하며 상하 이동
    CHECK(ed.moveCaret(CodeEditorMove::line_end).has_value());
    CHECK(ed.moveCaret(CodeEditorMove::down).has_value());
    auto pos1 = ed.document().positionAtByte(ed.selection().active_byte);
    CHECK(pos1.has_value() && pos1->line == 1 && pos1->grapheme_column == 3);
    CHECK(ed.moveCaret(CodeEditorMove::down).has_value());
    auto pos2 = ed.document().positionAtByte(ed.selection().active_byte);
    CHECK(pos2.has_value() && pos2->line == 2 && pos2->grapheme_column == 2); // "xy" 길이 2로 clamp
    CHECK(ed.moveCaret(CodeEditorMove::up).has_value());
    auto pos3 = ed.document().positionAtByte(ed.selection().active_byte);
    CHECK(pos3.has_value() && pos3->line == 1 && pos3->grapheme_column == 3); // preferred_column 3 복원
}

void testImeCompositionIsolationAndFocus() {
    auto created = CodeEditorModel::create("hello world");
    CHECK(created.has_value());
    auto& ed = *created.value();

    // 포커스 없이 조합 시작 거부
    CHECK(!ed.beginComposition().has_value());

    ed.setFocused(true);
    CHECK(ed.setSelection(6, 6).has_value());
    auto tok = ed.beginComposition();
    CHECK(tok.has_value());

    const std::array<TextFeedbackSpan, 1> fb{{{0, 3, TextFeedbackStyle::underline | TextFeedbackStyle::primary}}};
    CHECK(ed.updateComposition(*tok, "\xed\x95\x9c", {3, 3}, fb).has_value());

    // stale token 거부
    auto stale = ed.updateComposition(*tok + 99, "x", {1, 1});
    CHECK(!stale.has_value() && stale.error() == ErrorCode::stale_handle);

    // 조합 중 문서는 변경되지 않고, 뷰포트 프레임에만 프리뷰가 합성됨
    CHECK(ed.document().fullText() == std::string("hello world"));
    CHECK(!ed.document().canUndo());
    const LayoutRect vp{0, 0, 600, 200};
    auto frame = ed.layoutViewport(vp);
    CHECK(frame.has_value() && frame->lines.size() == 1);
    CHECK(frame->lines[0].text == "hello \xed\x95\x9c" "world");

    // 포커스 상실 시 문서/이력 오염 없이 조합 자동 취소
    ed.setFocused(false);
    CHECK(!ed.composition().has_value());
    CHECK(ed.document().fullText() == std::string("hello world"));
    CHECK(!ed.document().canUndo());

    // 재포커스 후 커밋 시 문서에 원자 반영
    ed.setFocused(true);
    auto tok2 = ed.beginComposition();
    CHECK(tok2.has_value());
    CHECK(ed.commitComposition(*tok2, "\xed\x95\x9c\xea\xb8\x80 ").has_value());
    CHECK(!ed.composition().has_value());
    CHECK(ed.document().fullText() == std::string("hello \xed\x95\x9c\xea\xb8\x80 world"));
    CHECK(ed.document().canUndo());
}

void test100MiBVisibleOnlyLayoutAndClipping() {
    // 약 100MiB 버퍼 (1,048,576행 × 100바이트 = 104,857,600바이트)
    constexpr std::size_t line_count = 1048576;
    const std::string sample_line(99, 'x');
    std::string big;
    big.reserve(line_count * 100);
    for (std::size_t i = 0; i < line_count; ++i) {
        big.append(sample_line);
        big.push_back('\n');
    }

    auto created = CodeEditorModel::create(big, CodeEditorConfig{20.0, 8.0, 56.0, 4, 4});
    CHECK(created.has_value());
    auto& ed = *created.value();
    CHECK(ed.document().byteLength() == line_count * 100);
    CHECK(ed.document().lineCount() == line_count + 1);

    const LayoutRect viewport{10.0, 20.0, 800.0, 400.0}; // 20px 행 기준 20행 가시
    // 500,000행으로 스크롤 및 국소 편집
    CHECK(ed.setScrollOffset(viewport, {0.0, 500000.0 * 20.0}).has_value());
    auto target_byte = ed.document().byteAtLineColumn(500000, 5);
    CHECK(target_byte.has_value());
    CHECK(ed.setSelection(*target_byte, *target_byte + 4).has_value());
    CHECK(ed.insertText("EDIT").has_value());
    CHECK(ed.setSelection(*target_byte, *target_byte + 4).has_value());

    // 가시 행 + overscan(4*2=8)만 실체화됨을 검증
    auto frame = ed.layoutViewport(viewport);
    CHECK(frame.has_value());
    CHECK(frame->first_visible_line == 500000);
    CHECK(frame->last_visible_line_exclusive == 500020);
    CHECK(frame->lines.size() == 28); // 20 visible + 4 top + 4 bottom
    CHECK(frame->caret_rect.has_value());
    CHECK(frame->selection_rects.size() == 1);
    CHECK(frame->lines[4].line_index == 500000);
    CHECK(frame->lines[4].text.substr(5, 4) == "EDIT");

    // MockRenderer 클리핑 리플레이: 모든 draw가 viewport 내부에 엄격히 클리핑됨
    auto cmds = ed.buildClippedCommands(viewport);
    CHECK(cmds.has_value());
    MockRenderer mock;
    CHECK(mock.replay(*cmds, ed.revision()).has_value());
    CHECK(!mock.recording()->draws().empty());
    for (const auto& draw : mock.recording()->draws()) {
        const auto& vb = draw.visible_bounds;
        CHECK(vb.x >= viewport.x - 1e-6);
        CHECK(vb.y >= viewport.y - 1e-6);
        CHECK(vb.x + vb.width <= viewport.x + viewport.width + 1e-6);
        CHECK(vb.y + vb.height <= viewport.y + viewport.height + 1e-6);
    }
}

} // namespace

int main() {
    testCaretSelectionClipboardAndUndo();
    testImeCompositionIsolationAndFocus();
    test100MiBVisibleOnlyLayoutAndClipping();
    if (g_failures > 0) {
        std::cerr << g_failures << " code editor contract checks failed\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
