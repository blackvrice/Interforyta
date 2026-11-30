#include <graphics-ui/core/code_editor.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <random>
#include <string>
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

void testMultiCaretDeterministicMergeAndAtomicUndo() {
    auto created = CodeEditorModel::create("alpha\nbeta\ngamma");
    CHECK(created.has_value());
    auto& ed = *created.value();

    // 겹침·역순·중복 선택을 넘겨도 결정적으로 병합
    const std::array<CodeEditorSelection, 4> overlapping{{
        {6, 10}, // "beta"
        {0, 3},  // "alp"
        {2, 5},  // "pha" -> [0, 3]과 겹쳐 [0, 5]로 병합
        {11, 11},
    }};
    CHECK(ed.setSelections(overlapping).has_value());
    auto sels = ed.selections();
    CHECK(sels.size() == 3);
    CHECK(sels[0].start() == 0 && sels[0].end() == 5);
    CHECK(sels[1].start() == 6 && sels[1].end() == 10);
    CHECK(sels[2].start() == 11 && sels[2].end() == 11);

    // 다중 선택 복사
    auto copied = ed.copy();
    CHECK(copied.has_value() && *copied == "alpha\nbeta");

    // 3개 커서 동시 삽입 -> 단일 원자 Undo/Redo
    CHECK(ed.insertText("X").has_value());
    CHECK(ed.document().fullText() == std::string("X\nX\nXgamma"));
    CHECK(ed.selections().size() == 3);

    // 다중 backspace
    CHECK(ed.backspace().has_value());
    CHECK(ed.document().fullText() == std::string("\n\ngamma"));

    // 2회 undo로 원래 텍스트 완벽 복원
    CHECK(ed.undo().has_value());
    CHECK(ed.document().fullText() == std::string("X\nX\nXgamma"));
    CHECK(ed.undo().has_value());
    CHECK(ed.document().fullText() == std::string("alpha\nbeta\ngamma"));
    CHECK(ed.redo().has_value());
    CHECK(ed.document().fullText() == std::string("X\nX\nXgamma"));
}

void testSearchReplaceAllAndIndentation() {
    auto created = CodeEditorModel::create("Foo foo foobar\nfoo_bar FOO");
    CHECK(created.has_value());
    auto& ed = *created.value();

    // 빈 쿼리 / 잘못된 UTF-8 거부
    CHECK(!ed.findAll("").has_value());
    CHECK(!ed.findAll(std::string_view("\xFF", 1)).has_value());

    // case-sensitive
    auto m1 = ed.findAll("foo", {true, false});
    CHECK(m1.has_value() && m1->size() == 3); // foo, foobar(앞3), foo_bar(앞3)

    // case-insensitive + whole_word
    auto m2 = ed.findAll("foo", {false, true});
    CHECK(m2.has_value() && m2->size() == 3); // Foo, foo, FOO

    // replaceAll 단일 원자 Undo
    auto replaced = ed.replaceAll("foo", "BAR", {false, true});
    CHECK(replaced.has_value() && *replaced == 3);
    CHECK(ed.document().fullText() == std::string("BAR BAR foobar\nfoo_bar BAR"));
    CHECK(ed.undo().has_value());
    CHECK(ed.document().fullText() == std::string("Foo foo foobar\nfoo_bar FOO"));

    // 두 행 선택 후 들여쓰기 / 내어쓰기
    CHECK(ed.setSelection(0, ed.document().byteLength()).has_value());
    auto ind = ed.indentSelectedLines(true);
    CHECK(ind.has_value() && *ind == 2);
    CHECK(ed.document().lineText(0) == std::string("    Foo foo foobar"));
    CHECK(ed.document().lineText(1) == std::string("    foo_bar FOO"));

    auto outd = ed.outdentSelectedLines();
    CHECK(outd.has_value() && *outd == 2);
    CHECK(ed.document().lineText(0) == std::string("Foo foo foobar"));
    CHECK(ed.document().lineText(1) == std::string("foo_bar FOO"));
}

void testFoldingAndLineIndexStability() {
    auto created = CodeEditorModel::create("L0\nL1\nL2\nL3\nL4\nL5");
    CHECK(created.has_value());
    auto& ed = *created.value();
    CHECK(ed.document().lineCount() == 6);

    // 잘못된 접기 범위 거부
    CHECK(!ed.foldRange(2, 2).has_value());
    CHECK(!ed.foldRange(3, 1).has_value());
    CHECK(!ed.foldRange(1, 6).has_value());

    CHECK(ed.foldRange(1, 3).has_value());
    // 겹치는 접기 거부
    CHECK(!ed.foldRange(2, 4).has_value());

    CHECK(ed.visibleLineCount() == 4);
    CHECK(!ed.isLineHidden(0));
    CHECK(!ed.isLineHidden(1));
    CHECK(ed.isLineHidden(2));
    CHECK(ed.isLineHidden(3));
    CHECK(!ed.isLineHidden(4));

    CHECK(ed.visualToDocumentLine(0) == std::optional<std::size_t>{0});
    CHECK(ed.visualToDocumentLine(1) == std::optional<std::size_t>{1});
    CHECK(ed.visualToDocumentLine(2) == std::optional<std::size_t>{4});
    CHECK(ed.visualToDocumentLine(3) == std::optional<std::size_t>{5});
    CHECK(!ed.visualToDocumentLine(4).has_value());
    CHECK(!ed.documentToVisualLine(2).has_value());
    CHECK(ed.documentToVisualLine(4) == std::optional<std::size_t>{2});

    // 뷰포트 레이아웃이 접힌 행(2, 3)을 건너뛰는지 검증
    auto frame = ed.layoutViewport({0, 0, 400, 200});
    CHECK(frame.has_value() && frame->lines.size() == 4);
    CHECK(frame->lines[0].text == "L0");
    CHECK(frame->lines[1].text == "L1");
    CHECK(frame->lines[2].text == "L4");
    CHECK(frame->lines[3].text == "L5");

    // 0행 앞에 새 행 삽입 시 fold [1, 3]이 [2, 4]로 자동 시프트
    CHECK(ed.setSelection(0, 0).has_value());
    CHECK(ed.insertText("NEW\n").has_value());
    auto folds = ed.foldedRanges();
    CHECK(folds.size() == 1 && folds[0].start_line == 2 && folds[0].end_line == 4);
    CHECK(ed.visibleLineCount() == 5);

    // unfoldAt
    auto unfolded = ed.unfoldAt(2);
    CHECK(unfolded.has_value() && *unfolded);
    CHECK(ed.visibleLineCount() == 7);
}

void testRandomMultiEditDifferentialInvariants() {
    auto created = CodeEditorModel::create("aa bb cc\ndd ee ff\ngg hh ii\njj kk ll\nmm nn oo\npp qq rr");
    CHECK(created.has_value());
    auto& ed = *created.value();
    CHECK(ed.foldRange(1, 2).has_value());

    std::mt19937_64 rng(20261130ull);
    for (int step = 0; step < 300; ++step) {
        const std::size_t len = ed.document().byteLength();
        const int op = static_cast<int>(rng() % 7);

        if (op == 0 && len > 0) {
            const std::size_t a = static_cast<std::size_t>(rng() % (len + 1));
            const std::size_t b = static_cast<std::size_t>(rng() % (len + 1));
            (void)ed.addCursor(a, b);
        } else if (op == 1) {
            const char* tokens[] = {"x", "yy", "\n", " "};
            CHECK(ed.insertText(tokens[rng() % 4]).has_value());
        } else if (op == 2) {
            CHECK(ed.backspace().has_value());
        } else if (op == 3) {
            CHECK(ed.indentSelectedLines(true).has_value());
        } else if (op == 4) {
            CHECK(ed.outdentSelectedLines().has_value());
        } else if (op == 5) {
            (void)ed.undo();
        } else {
            (void)ed.redo();
        }

        // 불변식 검증: selections 오름차순·비겹침·유효 경계
        auto sels = ed.selections();
        CHECK(!sels.empty());
        const std::size_t cur_len = ed.document().byteLength();
        for (std::size_t i = 0; i < sels.size(); ++i) {
            CHECK(sels[i].end() <= cur_len);
            if (i > 0) {
                CHECK(sels[i - 1].end() <= sels[i].start());
            }
        }

        // 불변식 검증: folds 비겹침 및 visual <-> document 역함수 일치
        const auto folds = ed.foldedRanges();
        const std::size_t lc = ed.document().lineCount();
        for (std::size_t i = 0; i < folds.size(); ++i) {
            CHECK(folds[i].start_line < folds[i].end_line);
            CHECK(folds[i].end_line < lc);
            if (i > 0) {
                CHECK(folds[i - 1].end_line < folds[i].start_line);
            }
        }
        const std::size_t vc = ed.visibleLineCount();
        for (std::size_t v = 0; v < vc; ++v) {
            auto d = ed.visualToDocumentLine(v);
            CHECK(d.has_value());
            CHECK(ed.documentToVisualLine(*d) == std::optional<std::size_t>{v});
        }
    }
}

} // namespace

int main() {
    testMultiCaretDeterministicMergeAndAtomicUndo();
    testSearchReplaceAllAndIndentation();
    testFoldingAndLineIndexStability();
    testRandomMultiEditDifferentialInvariants();
    if (g_failures > 0) {
        std::cerr << g_failures << " code editor advanced checks failed\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
