#include <graphics-ui/core/syntax.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <memory_resource>
#include <string>
#include <string_view>
#include <vector>

using namespace graphics_ui::core;

namespace {

int g_failures = 0;

void check(bool condition, const char* expr, int line) {
    if (!condition) {
        std::cerr << "FAIL line " << line << ": " << expr << '\n';
        ++g_failures;
    }
}

#define CHECK(...) check(static_cast<bool>(__VA_ARGS__), #__VA_ARGS__, __LINE__)

class TrackingMemoryResource final : public std::pmr::memory_resource {
public:
    explicit TrackingMemoryResource(std::pmr::memory_resource* upstream = std::pmr::new_delete_resource()) noexcept
        : upstream_(upstream) {}

    std::size_t liveBytes() const noexcept { return live_bytes_; }
    std::size_t peakBytes() const noexcept { return peak_bytes_; }

private:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override {
        void* ptr = upstream_->allocate(bytes, alignment);
        live_bytes_ += bytes;
        peak_bytes_ = std::max(peak_bytes_, live_bytes_);
        return ptr;
    }

    void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) noexcept override {
        live_bytes_ -= bytes;
        upstream_->deallocate(ptr, bytes, alignment);
    }

    bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
        return this == &other;
    }

    std::pmr::memory_resource* upstream_;
    std::size_t live_bytes_{};
    std::size_t peak_bytes_{};
};

bool hasToken(const SyntaxLineSpans& line_spans, std::string_view line_text, std::string_view needle, SyntaxTokenKind kind) {
    for (const auto& s : line_spans.spans) {
        if (s.kind == kind && s.end <= line_text.size() && line_text.substr(s.begin, s.end - s.begin) == needle) {
            return true;
        }
    }
    return false;
}

void verifyIncrementalMatchesFull(const TextDocument& doc, const SyntaxHighlighter& incremental, SyntaxLanguage lang) {
    auto reference = SyntaxHighlighter::create(lang);
    CHECK(reference.has_value());
    const auto full_sync = (*reference)->sync(doc);
    CHECK(full_sync.has_value());
    CHECK(incremental.syncedRevision() == doc.revision());
    CHECK(incremental.lineCount() == doc.lineCount());

    for (std::size_t line = 0; line < doc.lineCount(); ++line) {
        const auto inc_spans = incremental.lineSpans(doc.revision(), line);
        const auto ref_spans = (*reference)->lineSpans(doc.revision(), line);
        CHECK(inc_spans.has_value() && ref_spans.has_value());
        if (inc_spans && ref_spans) {
            CHECK(*inc_spans == *ref_spans);
            CHECK(validateSyntaxLineSpans(doc, *inc_spans).has_value());
        }
    }
}

std::uint64_t nextRand(std::uint64_t& state) noexcept {
    auto x = (state += 0x9e3779b97f4a7c15ull);
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

// ---------- Test 1: C++ / GXML / GCSS 기준 토큰화 및 오류 복구 ----------
void testLanguageReferenceAndErrors() {
    TrackingMemoryResource mem;
    {
        // C++
        const std::string cpp_src =
            "#include <vector>\n"
            "constexpr int value = 0x2a; // 한글 주석\n"
            "/* multi-line\n"
            "   comment */\n"
            "const char* raw = R\"tag(line1\n"
            "line2)tag\";\n"
            "const char* bad = \"unterminated\n"
            "*/ int after = 1;\n";

        auto doc = TextDocument::create(cpp_src, TextDocumentOptions{16, 4096, &mem});
        auto hl = SyntaxHighlighter::create(SyntaxLanguage::cpp, SyntaxHighlighterOptions{&mem});
        CHECK(doc.has_value() && hl.has_value());
        const auto synced = (*hl)->sync(**doc);
        CHECK(synced.has_value());
        CHECK(synced->total_lines == (*doc)->lineCount());

        const auto l0 = (*hl)->lineSpans(0, 0);
        const auto l1 = (*hl)->lineSpans(0, 1);
        const auto l2 = (*hl)->lineSpans(0, 2);
        const auto l3 = (*hl)->lineSpans(0, 3);
        const auto l4 = (*hl)->lineSpans(0, 4);
        const auto l5 = (*hl)->lineSpans(0, 5);
        const auto l6 = (*hl)->lineSpans(0, 6);
        const auto l7 = (*hl)->lineSpans(0, 7);
        CHECK(l0 && l1 && l2 && l3 && l4 && l5 && l6 && l7);

        CHECK(hasToken(*l0, *(*doc)->lineText(0), "#include <vector>", SyntaxTokenKind::preprocessor));
        CHECK(hasToken(*l1, *(*doc)->lineText(1), "constexpr", SyntaxTokenKind::keyword));
        CHECK(hasToken(*l1, *(*doc)->lineText(1), "int", SyntaxTokenKind::type_name));
        CHECK(hasToken(*l1, *(*doc)->lineText(1), "0x2a", SyntaxTokenKind::number_literal));
        CHECK(hasToken(*l1, *(*doc)->lineText(1), "// 한글 주석", SyntaxTokenKind::comment));
        CHECK(hasToken(*l2, *(*doc)->lineText(2), "/* multi-line", SyntaxTokenKind::comment));
        CHECK(hasToken(*l3, *(*doc)->lineText(3), "   comment */", SyntaxTokenKind::comment));
        CHECK(hasToken(*l4, *(*doc)->lineText(4), "R\"tag(line1", SyntaxTokenKind::string_literal));
        CHECK(hasToken(*l5, *(*doc)->lineText(5), "line2)tag\"", SyntaxTokenKind::string_literal));
        CHECK(hasToken(*l6, *(*doc)->lineText(6), "\"unterminated", SyntaxTokenKind::error));
        CHECK(hasToken(*l7, *(*doc)->lineText(7), "*/", SyntaxTokenKind::error));
        CHECK(hasToken(*l7, *(*doc)->lineText(7), "int", SyntaxTokenKind::type_name));
    }

    {
        // GXML
        const std::string gxml_src =
            "<!-- multi-line\n"
            "comment -->\n"
            "<Window id=\"root\" enabled=\"true\">\n"
            "  <TextBlock text=\"{state.title}\">{state.count}</TextBlock>\n"
            "  <Broken attr=\"unterminated>\n"
            "</Window>\n";

        auto doc = TextDocument::create(gxml_src, TextDocumentOptions{16, 4096, &mem});
        auto hl = SyntaxHighlighter::create(SyntaxLanguage::gxml, SyntaxHighlighterOptions{&mem});
        CHECK(doc.has_value() && hl.has_value());
        CHECK((*hl)->sync(**doc).has_value());

        const auto l0 = (*hl)->lineSpans(0, 0);
        const auto l1 = (*hl)->lineSpans(0, 1);
        const auto l2 = (*hl)->lineSpans(0, 2);
        const auto l3 = (*hl)->lineSpans(0, 3);
        const auto l4 = (*hl)->lineSpans(0, 4);
        CHECK(l0 && l1 && l2 && l3 && l4);

        CHECK(hasToken(*l0, *(*doc)->lineText(0), "<!-- multi-line", SyntaxTokenKind::comment));
        CHECK(hasToken(*l1, *(*doc)->lineText(1), "comment -->", SyntaxTokenKind::comment));
        CHECK(hasToken(*l2, *(*doc)->lineText(2), "Window", SyntaxTokenKind::tag_name));
        CHECK(hasToken(*l2, *(*doc)->lineText(2), "id", SyntaxTokenKind::attribute_name));
        CHECK(hasToken(*l2, *(*doc)->lineText(2), "\"root\"", SyntaxTokenKind::string_literal));
        CHECK(hasToken(*l3, *(*doc)->lineText(3), "{state.count}", SyntaxTokenKind::preprocessor));
        CHECK(hasToken(*l4, *(*doc)->lineText(4), "\"unterminated>", SyntaxTokenKind::error));
    }

    {
        // GCSS
        const std::string gcss_src =
            "@theme dark;\n"
            ".panel #header {\n"
            "  /* block\n"
            "     comment */\n"
            "  background-color: #1e293b;\n"
            "  padding: 12px;\n"
            "}\n";

        auto doc = TextDocument::create(gcss_src, TextDocumentOptions{16, 4096, &mem});
        auto hl = SyntaxHighlighter::create(SyntaxLanguage::gcss, SyntaxHighlighterOptions{&mem});
        CHECK(doc.has_value() && hl.has_value());
        CHECK((*hl)->sync(**doc).has_value());

        const auto l0 = (*hl)->lineSpans(0, 0);
        const auto l1 = (*hl)->lineSpans(0, 1);
        const auto l2 = (*hl)->lineSpans(0, 2);
        const auto l3 = (*hl)->lineSpans(0, 3);
        const auto l4 = (*hl)->lineSpans(0, 4);
        const auto l5 = (*hl)->lineSpans(0, 5);
        CHECK(l0 && l1 && l2 && l3 && l4 && l5);

        CHECK(hasToken(*l0, *(*doc)->lineText(0), "@theme", SyntaxTokenKind::preprocessor));
        CHECK(hasToken(*l1, *(*doc)->lineText(1), ".panel", SyntaxTokenKind::type_name));
        CHECK(hasToken(*l1, *(*doc)->lineText(1), "#header", SyntaxTokenKind::tag_name));
        CHECK(hasToken(*l2, *(*doc)->lineText(2), "/* block", SyntaxTokenKind::comment));
        CHECK(hasToken(*l3, *(*doc)->lineText(3), "     comment */", SyntaxTokenKind::comment));
        CHECK(hasToken(*l4, *(*doc)->lineText(4), "background-color", SyntaxTokenKind::property_name));
        CHECK(hasToken(*l4, *(*doc)->lineText(4), "#1e293b", SyntaxTokenKind::number_literal));
        CHECK(hasToken(*l5, *(*doc)->lineText(5), "padding", SyntaxTokenKind::property_name));
        CHECK(hasToken(*l5, *(*doc)->lineText(5), "12px", SyntaxTokenKind::number_literal));
    }

    CHECK(mem.liveBytes() == 0);
}

// ---------- Test 2: Stale Revision 거부 ----------
void testStaleRevisionRejection() {
    TrackingMemoryResource mem;
    {
        auto doc = TextDocument::create("int a = 1;\nint b = 2;\n", TextDocumentOptions{16, 4096, &mem});
        auto hl = SyntaxHighlighter::create(SyntaxLanguage::cpp, SyntaxHighlighterOptions{&mem});
        CHECK(doc.has_value() && hl.has_value());

        // 미동기화 상태 조회 거부
        CHECK(!(*hl)->isSynced());
        CHECK((*hl)->lineSpans(0, 0) == std::unexpected(ErrorCode::stale_handle));

        CHECK((*hl)->sync(**doc).has_value());
        const auto snap0 = (*doc)->snapshot();
        const auto rev0_line0 = (*hl)->lineSpans(0, 0);
        CHECK(snap0.has_value() && rev0_line0.has_value());
        CHECK(validateSyntaxLineSpans(*snap0, *rev0_line0).has_value());

        const auto e1 = (*doc)->applyEdit(0, TextDocumentEdit{8, 9, "99"});
        CHECK(e1.has_value());

        // 문서는 rev 1이지만 highlighter는 아직 rev 0 -> rev 1 조회 거부, rev 0 스팬은 doc(rev 1)에서 stale 거부
        CHECK((*hl)->lineSpans(1, 0) == std::unexpected(ErrorCode::stale_handle));
        CHECK(validateSyntaxLineSpans(**doc, *rev0_line0) == std::unexpected(ErrorCode::stale_handle));

        const auto inc1 = (*hl)->applyEdit(**doc, *e1);
        CHECK(inc1.has_value());
        CHECK((*hl)->lineSpans(0, 0) == std::unexpected(ErrorCode::stale_handle));
        CHECK((*hl)->rangeSpans(0, 0, 2) == std::unexpected(ErrorCode::stale_handle));
        // 이전 edit 결과 재적용 시 stale_handle 거부
        CHECK((*hl)->applyEdit(**doc, *e1) == std::unexpected(ErrorCode::stale_handle));
    }
    CHECK(mem.liveBytes() == 0);
}

// ---------- Test 3: 증분 Dirty Line 수렴 및 블록 주석 전파 ----------
void testIncrementalDirtyLines() {
    TrackingMemoryResource mem;
    {
        auto doc = TextDocument::create("int a = 1;\nint b = 2;\nint c = 3;\nint d = 4;\n", TextDocumentOptions{16, 4096, &mem});
        auto hl = SyntaxHighlighter::create(SyntaxLanguage::cpp, SyntaxHighlighterOptions{&mem});
        CHECK(doc.has_value() && hl.has_value());
        CHECK((*hl)->sync(**doc).has_value());

        // 1) 단일 행 편집: 1행만 dirty 되어야 함
        const auto e1 = (*doc)->applyEdit(0, TextDocumentEdit{8, 9, "99"});
        CHECK(e1.has_value());
        const auto inc1 = (*hl)->applyEdit(**doc, *e1);
        CHECK(inc1.has_value());
        CHECK(inc1->revision == 1);
        CHECK(inc1->first_dirty_line == 0);
        CHECK(inc1->dirty_line_count == 1);
        verifyIncrementalMatchesFull(**doc, **hl, SyntaxLanguage::cpp);

        // 2) 블록 주석 열기(/*) -> 0행부터 문서 끝까지 전파
        const auto e2 = (*doc)->applyEdit(1, TextDocumentEdit{0, 0, "/* "});
        CHECK(e2.has_value());
        const auto inc2 = (*hl)->applyEdit(**doc, *e2);
        CHECK(inc2.has_value());
        CHECK(inc2->dirty_line_count == (*doc)->lineCount());
        verifyIncrementalMatchesFull(**doc, **hl, SyntaxLanguage::cpp);

        // 3) 2행에 블록 주석 닫기(*/) 추가 -> 2행부터 끝까지 복원 전파
        const auto l2_range = (*doc)->lineRange(2);
        CHECK(l2_range.has_value());
        const auto e3 = (*doc)->applyEdit(2, TextDocumentEdit{l2_range->start, l2_range->start, "*/ "});
        CHECK(e3.has_value());
        const auto inc3 = (*hl)->applyEdit(**doc, *e3);
        CHECK(inc3.has_value());
        CHECK(inc3->first_dirty_line == 2);
        CHECK(inc3->dirty_line_count >= 2);
        verifyIncrementalMatchesFull(**doc, **hl, SyntaxLanguage::cpp);
    }
    CHECK(mem.liveBytes() == 0);
}

// ---------- Test 3: C++/GXML/GCSS 랜덤 증분 편집 등가성 퍼징 ----------
void testIncrementalEquivalenceFuzz() {
    struct LangCase {
        SyntaxLanguage lang;
        std::string_view init;
        std::array<std::string_view, 12> snippets;
    };

    static constexpr std::array<LangCase, 3> kCases{{
        {
            SyntaxLanguage::cpp,
            "int main() {\n  /* block\n  comment */\n  return 0;\n}\n",
            {"/* ", " */", "// note\n", "R\"d(", ")d\"", "constexpr ", "\"str\"", "\n", "", "int x = 42;\n", "한글", "\\\n"},
        },
        {
            SyntaxLanguage::gxml,
            "<Window id=\"w\">\n  <!-- note -->\n  <Button text=\"{ok}\"/>\n</Window>\n",
            {"<!-- ", " -->", "<![CDATA[", "]]>", "<Panel ", " id=\"a\">", "</Panel>", "{state.x}", "\n", "", "한글", "\""},
        },
        {
            SyntaxLanguage::gcss,
            "@theme light;\n.card {\n  color: #fff;\n  padding: 8px;\n}\n",
            {"/* ", " */", "{\n", "}\n", "margin: 10px;\n", ".btn ", "#id ", "@media ", "\n", "", "\"font\"", "한글"},
        },
    }};

    for (std::size_t idx = 0; idx < kCases.size(); ++idx) {
        TrackingMemoryResource mem;
        {
            const auto& tc = kCases[idx];
            auto doc = TextDocument::create(tc.init, TextDocumentOptions{32, 65536, &mem});
            auto hl = SyntaxHighlighter::create(tc.lang, SyntaxHighlighterOptions{&mem});
            CHECK(doc.has_value() && hl.has_value());
            CHECK((*hl)->sync(**doc).has_value());

            std::uint64_t rng = 0x13050001ull + idx * 0x9e3779b9ull;
            for (int step = 0; step < 250; ++step) {
                const auto text = *(*doc)->fullText();
                std::vector<std::size_t> offs{0};
                for (std::size_t i = 1; i < text.size(); ++i) {
                    if ((static_cast<unsigned char>(text[i]) & 0xc0u) != 0x80u) offs.push_back(i);
                }
                if (!text.empty()) offs.push_back(text.size());

                const auto act = nextRand(rng) % 100;
                Result<TextDocumentEditResult> edit_res = std::unexpected(ErrorCode::invalid_argument);
                if (act < 80 || (!(*doc)->canUndo() && !(*doc)->canRedo())) {
                    const std::size_t i1 = nextRand(rng) % offs.size();
                    const std::size_t i2 = nextRand(rng) % offs.size();
                    const std::size_t b = offs[std::min(i1, i2)];
                    const std::size_t e = offs[std::max(i1, i2)];
                    const auto snip = tc.snippets[nextRand(rng) % tc.snippets.size()];
                    edit_res = (*doc)->applyEdit((*doc)->revision(), TextDocumentEdit{b, e, snip});
                } else if (act < 92 && (*doc)->canUndo()) {
                    edit_res = (*doc)->undo((*doc)->revision());
                } else if ((*doc)->canRedo()) {
                    edit_res = (*doc)->redo((*doc)->revision());
                }

                if (edit_res) {
                    const auto inc = (*hl)->applyEdit(**doc, *edit_res);
                    CHECK(inc.has_value());
                    verifyIncrementalMatchesFull(**doc, **hl, tc.lang);
                }
            }
        }
        CHECK(mem.liveBytes() == 0);
    }
}

} // namespace

int main() {
    testLanguageReferenceAndErrors();
    testStaleRevisionRejection();
    testIncrementalDirtyLines();
    testIncrementalEquivalenceFuzz();

    if (g_failures != 0) {
        std::cerr << "Total failures: " << g_failures << '\n';
        return 1;
    }
    std::cout << "core_syntax_contracts: PASS\n";
    return 0;
}
