#include <graphics-ui/core/code_editor.hpp>
#include <graphics-ui/core/syntax.hpp>
#include <graphics-ui/core/text.hpp>
#include <graphics-ui/core/text_document.hpp>

#include <iostream>
#include <string>

using namespace graphics_ui::core;

int main() {
    const auto bounds = textBoundaries("e\xcc\x81");
    if (!bounds || bounds->graphemes != std::vector<std::size_t>{0, 3}) return 1;

    auto doc = TextDocument::create("int main() {\n    return 0;\n}\n");
    if (!doc || (*doc)->lineCount() < 3) return 2;

    auto hl = SyntaxHighlighter::create(SyntaxLanguage::cpp);
    if (!hl || !(*hl)->sync(**doc)) return 3;
    const auto spans = (*hl)->lineSpans((*doc)->revision(), 0);
    if (!spans || spans->spans.empty() || !validateSyntaxLineSpans(**doc, *spans)) return 3;

    auto ed = CodeEditorModel::create("int x = 1;\nint y = 2;\n");
    if (!ed || !(*ed)->insertText("/* ok */ ") || !(*ed)->undo()) return 4;

    std::cout << "entrypoint_text PASS (lines=" << (*doc)->lineCount()
              << ", syntax_spans=" << spans->spans.size() << ")\n";
    return 0;
}
