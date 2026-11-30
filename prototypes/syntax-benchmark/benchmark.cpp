#include <graphics-ui/core/syntax.hpp>
#include <graphics-ui/core/text_document.hpp>

#include <tree_sitter/api.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <memory_resource>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

extern "C" {
const TSLanguage* tree_sitter_cpp(void);
const TSLanguage* tree_sitter_xml(void);
const TSLanguage* tree_sitter_css(void);
}

using namespace graphics_ui::core;

namespace {

// ---------- Tree-sitter 전용 할당기 계측 ----------
struct TsAllocStats {
    std::mutex mu;
    std::unordered_map<void*, std::size_t> sizes;
    std::size_t live{};
    std::size_t peak{};

    void reset() {
        std::lock_guard lock(mu);
        sizes.clear();
        live = 0;
        peak = 0;
    }
};

TsAllocStats g_ts_alloc;

void* tsTrackedMalloc(std::size_t size) {
    void* p = std::malloc(size ? size : 1);
    if (p) {
        std::lock_guard lock(g_ts_alloc.mu);
        g_ts_alloc.sizes[p] = size;
        g_ts_alloc.live += size;
        g_ts_alloc.peak = std::max(g_ts_alloc.peak, g_ts_alloc.live);
    }
    return p;
}

void* tsTrackedCalloc(std::size_t count, std::size_t size) {
    const std::size_t total = count * size;
    void* p = std::calloc(count ? count : 1, size ? size : 1);
    if (p) {
        std::lock_guard lock(g_ts_alloc.mu);
        g_ts_alloc.sizes[p] = total;
        g_ts_alloc.live += total;
        g_ts_alloc.peak = std::max(g_ts_alloc.peak, g_ts_alloc.live);
    }
    return p;
}

void* tsTrackedRealloc(void* ptr, std::size_t size) {
    if (!ptr) return tsTrackedMalloc(size);
    if (size == 0) {
        std::lock_guard lock(g_ts_alloc.mu);
        auto it = g_ts_alloc.sizes.find(ptr);
        if (it != g_ts_alloc.sizes.end()) {
            g_ts_alloc.live -= it->second;
            g_ts_alloc.sizes.erase(it);
        }
        std::free(ptr);
        return nullptr;
    }
    std::size_t old_size = 0;
    {
        std::lock_guard lock(g_ts_alloc.mu);
        auto it = g_ts_alloc.sizes.find(ptr);
        if (it != g_ts_alloc.sizes.end()) {
            old_size = it->second;
            g_ts_alloc.sizes.erase(it);
            g_ts_alloc.live -= old_size;
        }
    }
    void* np = std::realloc(ptr, size);
    if (np) {
        std::lock_guard lock(g_ts_alloc.mu);
        g_ts_alloc.sizes[np] = size;
        g_ts_alloc.live += size;
        g_ts_alloc.peak = std::max(g_ts_alloc.peak, g_ts_alloc.live);
    }
    return np;
}

void tsTrackedFree(void* ptr) {
    if (!ptr) return;
    {
        std::lock_guard lock(g_ts_alloc.mu);
        auto it = g_ts_alloc.sizes.find(ptr);
        if (it != g_ts_alloc.sizes.end()) {
            g_ts_alloc.live -= it->second;
            g_ts_alloc.sizes.erase(it);
        }
    }
    std::free(ptr);
}

// ---------- PMR 할당기 계측 ----------
class PmrTracker final : public std::pmr::memory_resource {
public:
    std::size_t live() const noexcept { return live_; }
    std::size_t peak() const noexcept { return peak_; }
    void resetPeak() noexcept { peak_ = live_; }

private:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override {
        void* p = std::pmr::new_delete_resource()->allocate(bytes, alignment);
        live_ += bytes;
        peak_ = std::max(peak_, live_);
        return p;
    }
    void do_deallocate(void* p, std::size_t bytes, std::size_t alignment) noexcept override {
        live_ -= bytes;
        std::pmr::new_delete_resource()->deallocate(p, bytes, alignment);
    }
    bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
        return this == &other;
    }

    std::size_t live_{};
    std::size_t peak_{};
};

double percentileUs(std::vector<double> samples, double p) {
    if (samples.empty()) return 0.0;
    std::sort(samples.begin(), samples.end());
    const std::size_t idx = std::min(
        samples.size() - 1,
        static_cast<std::size_t>((p / 100.0) * static_cast<double>(samples.size() - 1) + 0.5));
    return samples[idx];
}

// ---------- 코퍼스 생성 (동일 C++ / GXML / GCSS ~120 KiB + 오류 케이스) ----------
std::string buildCorpus(SyntaxLanguage lang, std::size_t repeat_blocks) {
    std::string out;
    out.reserve(repeat_blocks * 420);
    for (std::size_t i = 0; i < repeat_blocks; ++i) {
        if (lang == SyntaxLanguage::cpp) {
            out += "// Component block " + std::to_string(i) + " 한글 주석\n";
            out += "namespace widget_" + std::to_string(i) + " {\n";
            out += "constexpr uint32_t kMask = 0xFF00u;\n";
            out += "/* block comment line 1\n";
            out += "   block comment line 2 */\n";
            out += "int compute(int x, double scale) {\n";
            out += "    const char* label = \"Settings Panel\";\n";
            out += "    if (x > 10 && scale > 1.5) return x * 2;\n";
            out += "    return x + 1;\n";
            out += "}\n";
            out += "} // namespace\n\n";
        } else if (lang == SyntaxLanguage::gxml) {
            out += "<!-- Panel section " + std::to_string(i) + " 한글 -->\n";
            out += "<Panel id=\"panel_" + std::to_string(i) + "\" orientation=\"vertical\">\n";
            out += "  <TextBlock id=\"title_" + std::to_string(i) + "\" text=\"{state.title}\">Heading</TextBlock>\n";
            out += "  <Button id=\"save_" + std::to_string(i) + "\" enabled=\"{state.can_save}\" text=\"Save\"/>\n";
            out += "  <Slider id=\"zoom_" + std::to_string(i) + "\" value=\"{state.zoom}\"/>\n";
            out += "</Panel>\n\n";
        } else if (lang == SyntaxLanguage::gcss) {
            out += "/* Theme rule " + std::to_string(i) + " 한글 */\n";
            out += "@theme dark;\n";
            out += ".panel-" + std::to_string(i) + " #header {\n";
            out += "  background-color: #1e293b;\n";
            out += "  padding: 12px;\n";
            out += "  margin: 4px;\n";
            out += "  font-family: \"Segoe UI\";\n";
            out += "}\n\n";
        }
    }
    return out;
}

std::string malformedSample(SyntaxLanguage lang) {
    switch (lang) {
    case SyntaxLanguage::cpp:
        return "int f() { const char* s = \"unterminated\n  /* unclosed\n  int x = 1; }\n";
    case SyntaxLanguage::gxml:
        return "<Window id=\"broken\" attr=\"unterminated>\n  <!-- unclosed\n  <Button/>\n";
    case SyntaxLanguage::gcss:
        return ".card { color: \"unterminated\n  /* unclosed\n  padding: 8px; }\n";
    default:
        return "";
    }
}

const char* langName(SyntaxLanguage lang) {
    switch (lang) {
    case SyntaxLanguage::cpp: return "cpp";
    case SyntaxLanguage::gxml: return "gxml";
    case SyntaxLanguage::gcss: return "gcss";
    default: return "plain";
    }
}

const TSLanguage* tsLangFor(SyntaxLanguage lang) {
    switch (lang) {
    case SyntaxLanguage::cpp: return tree_sitter_cpp();
    case SyntaxLanguage::gxml: return tree_sitter_xml();
    case SyntaxLanguage::gcss: return tree_sitter_css();
    default: return nullptr;
    }
}

struct BenchMetrics {
    double full_p50_us{};
    double full_p95_us{};
    double local_edit_p50_us{};
    double local_edit_p95_us{};
    double comment_toggle_p50_us{};
    double comment_toggle_p95_us{};
    std::size_t steady_bytes{};
    std::size_t peak_bytes{};
    std::size_t retired_live_bytes{};
    bool error_recovery_ok{};
};

BenchMetrics benchmarkDirectLexical(SyntaxLanguage lang, const std::string& corpus) {
    using Clock = std::chrono::steady_clock;
    BenchMetrics m{};
    PmrTracker pmr;

    {
        auto doc = *TextDocument::create(corpus);
        auto hl = *SyntaxHighlighter::create(lang, SyntaxHighlighterOptions{&pmr});

        // 1) Full initial parse (15 runs)
        std::vector<double> full_samples;
        for (int i = 0; i < 15; ++i) {
            auto t0 = Clock::now();
            auto res = hl->sync(*doc);
            auto t1 = Clock::now();
            if (!res) std::abort();
            full_samples.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        }
        m.full_p50_us = percentileUs(full_samples, 50.0);
        m.full_p95_us = percentileUs(full_samples, 95.0);
        m.steady_bytes = pmr.live();

        // 2) Local single-line edits (64 edits near middle of file)
        const std::size_t mid_line = doc->lineCount() / 2;
        std::vector<double> local_samples;
        for (int i = 0; i < 64; ++i) {
            const auto lr = *doc->lineRange(mid_line);
            const std::size_t pos = lr.content_end;
            const std::string_view ins = (i % 2 == 0) ? " " : "";
            const std::size_t rem = (i % 2 == 0) ? 0 : 1;
            const auto edit = *doc->applyEdit(doc->revision(), TextDocumentEdit{pos - rem, pos, ins});
            auto t0 = Clock::now();
            auto res = hl->applyEdit(*doc, edit);
            auto t1 = Clock::now();
            if (!res) std::abort();
            local_samples.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        }
        m.local_edit_p50_us = percentileUs(local_samples, 50.0);
        m.local_edit_p95_us = percentileUs(local_samples, 95.0);

        // 3) Multi-line block comment toggle near middle (32 toggles)
        const std::string_view open_tok = (lang == SyntaxLanguage::gxml) ? "<!-- " : "/* ";
        std::vector<double> toggle_samples;
        for (int i = 0; i < 32; ++i) {
            const auto lr = *doc->lineRange(mid_line);
            TextDocumentEdit ed = (i % 2 == 0)
                ? TextDocumentEdit{lr.start, lr.start, open_tok}
                : TextDocumentEdit{lr.start, lr.start + open_tok.size(), ""};
            const auto edit = *doc->applyEdit(doc->revision(), ed);
            auto t0 = Clock::now();
            auto res = hl->applyEdit(*doc, edit);
            auto t1 = Clock::now();
            if (!res) std::abort();
            toggle_samples.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        }
        m.comment_toggle_p50_us = percentileUs(toggle_samples, 50.0);
        m.comment_toggle_p95_us = percentileUs(toggle_samples, 95.0);
        m.peak_bytes = pmr.peak();

        // 4) Error recovery check
        auto err_doc = *TextDocument::create(malformedSample(lang));
        auto err_hl = *SyntaxHighlighter::create(lang, SyntaxHighlighterOptions{&pmr});
        auto err_sync = err_hl->sync(*err_doc);
        bool saw_error_span = false;
        if (err_sync) {
            for (std::size_t line = 0; line < err_doc->lineCount(); ++line) {
                auto ls = err_hl->lineSpans(err_doc->revision(), line);
                if (ls) {
                    for (const auto& sp : ls->spans) {
                        if (sp.kind == SyntaxTokenKind::error) saw_error_span = true;
                    }
                }
            }
        }
        m.error_recovery_ok = err_sync.has_value() && saw_error_span;
    }

    m.retired_live_bytes = pmr.live();
    return m;
}

TSPoint pointAtByte(std::string_view text, std::size_t byte_offset) {
    uint32_t row = 0;
    uint32_t col = 0;
    for (std::size_t i = 0; i < byte_offset && i < text.size(); ++i) {
        if (text[i] == '\n') {
            ++row;
            col = 0;
        } else {
            ++col;
        }
    }
    return TSPoint{row, col};
}

BenchMetrics benchmarkTreeSitter(SyntaxLanguage lang, const std::string& corpus) {
    using Clock = std::chrono::steady_clock;
    BenchMetrics m{};
    g_ts_alloc.reset();
    ts_set_allocator(tsTrackedMalloc, tsTrackedCalloc, tsTrackedRealloc, tsTrackedFree);

    TSParser* parser = ts_parser_new();
    ts_parser_set_language(parser, tsLangFor(lang));

    // 1) Full initial parse (15 runs)
    std::vector<double> full_samples;
    TSTree* tree = nullptr;
    for (int i = 0; i < 15; ++i) {
        if (tree) { ts_tree_delete(tree); tree = nullptr; }
        auto t0 = Clock::now();
        tree = ts_parser_parse_string(parser, nullptr, corpus.data(), static_cast<uint32_t>(corpus.size()));
        auto t1 = Clock::now();
        if (!tree) std::abort();
        full_samples.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
    }
    m.full_p50_us = percentileUs(full_samples, 50.0);
    m.full_p95_us = percentileUs(full_samples, 95.0);
    {
        std::lock_guard lock(g_ts_alloc.mu);
        m.steady_bytes = g_ts_alloc.live;
    }

    // 2) Local single-line edits (64 edits near middle)
    std::string text = corpus;
    std::size_t mid_nl = text.find('\n', text.size() / 2);
    if (mid_nl == std::string::npos) mid_nl = text.size();
    std::vector<double> local_samples;
    for (int i = 0; i < 64; ++i) {
        const bool insert = (i % 2 == 0);
        const std::size_t pos = insert ? mid_nl : (mid_nl - 1);
        const std::size_t old_end = insert ? pos : pos + 1;
        const std::size_t new_end = insert ? pos + 1 : pos;
        const TSPoint start_pt = pointAtByte(text, pos);
        const TSPoint old_end_pt = pointAtByte(text, old_end);
        if (insert) { text.insert(pos, " "); ++mid_nl; }
        else { text.erase(pos, 1); --mid_nl; }
        const TSPoint new_end_pt = pointAtByte(text, new_end);

        TSInputEdit edit{
            static_cast<uint32_t>(pos),
            static_cast<uint32_t>(old_end),
            static_cast<uint32_t>(new_end),
            start_pt,
            old_end_pt,
            new_end_pt,
        };
        auto t0 = Clock::now();
        ts_tree_edit(tree, &edit);
        TSTree* next_tree = ts_parser_parse_string(parser, tree, text.data(), static_cast<uint32_t>(text.size()));
        auto t1 = Clock::now();
        ts_tree_delete(tree);
        tree = next_tree;
        if (!tree) std::abort();
        local_samples.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
    }
    m.local_edit_p50_us = percentileUs(local_samples, 50.0);
    m.local_edit_p95_us = percentileUs(local_samples, 95.0);

    // 3) Multi-line block comment toggle near middle (32 toggles)
    const std::string_view open_tok = (lang == SyntaxLanguage::gxml) ? "<!-- " : "/* ";
    const std::size_t line_start = text.rfind('\n', mid_nl - 1) + 1;
    std::vector<double> toggle_samples;
    for (int i = 0; i < 32; ++i) {
        const bool insert = (i % 2 == 0);
        const std::size_t old_end = insert ? line_start : line_start + open_tok.size();
        const std::size_t new_end = insert ? line_start + open_tok.size() : line_start;
        const TSPoint start_pt = pointAtByte(text, line_start);
        const TSPoint old_end_pt = pointAtByte(text, old_end);
        if (insert) text.insert(line_start, open_tok);
        else text.erase(line_start, open_tok.size());
        const TSPoint new_end_pt = pointAtByte(text, new_end);

        TSInputEdit edit{
            static_cast<uint32_t>(line_start),
            static_cast<uint32_t>(old_end),
            static_cast<uint32_t>(new_end),
            start_pt,
            old_end_pt,
            new_end_pt,
        };
        auto t0 = Clock::now();
        ts_tree_edit(tree, &edit);
        TSTree* next_tree = ts_parser_parse_string(parser, tree, text.data(), static_cast<uint32_t>(text.size()));
        auto t1 = Clock::now();
        ts_tree_delete(tree);
        tree = next_tree;
        if (!tree) std::abort();
        toggle_samples.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
    }
    m.comment_toggle_p50_us = percentileUs(toggle_samples, 50.0);
    m.comment_toggle_p95_us = percentileUs(toggle_samples, 95.0);
    {
        std::lock_guard lock(g_ts_alloc.mu);
        m.peak_bytes = g_ts_alloc.peak;
    }

    // 4) Error recovery check
    const std::string bad = malformedSample(lang);
    TSTree* err_tree = ts_parser_parse_string(parser, nullptr, bad.data(), static_cast<uint32_t>(bad.size()));
    m.error_recovery_ok = err_tree != nullptr && ts_node_has_error(ts_tree_root_node(err_tree));
    if (err_tree) ts_tree_delete(err_tree);

    ts_tree_delete(tree);
    ts_parser_delete(parser);
    {
        std::lock_guard lock(g_ts_alloc.mu);
        m.retired_live_bytes = g_ts_alloc.live;
    }
    return m;
}

void printMetricsJson(const char* candidate, const char* lang, std::size_t corpus_bytes, const BenchMetrics& m, bool trailing_comma) {
    std::cout << std::fixed << std::setprecision(2)
              << "    {\"candidate\":\"" << candidate
              << "\",\"language\":\"" << lang
              << "\",\"corpus_bytes\":" << corpus_bytes
              << ",\"full_p50_us\":" << m.full_p50_us
              << ",\"full_p95_us\":" << m.full_p95_us
              << ",\"local_edit_p50_us\":" << m.local_edit_p50_us
              << ",\"local_edit_p95_us\":" << m.local_edit_p95_us
              << ",\"comment_toggle_p50_us\":" << m.comment_toggle_p50_us
              << ",\"comment_toggle_p95_us\":" << m.comment_toggle_p95_us
              << ",\"steady_bytes\":" << m.steady_bytes
              << ",\"peak_bytes\":" << m.peak_bytes
              << ",\"retired_live_bytes\":" << m.retired_live_bytes
              << ",\"error_recovery_ok\":" << (m.error_recovery_ok ? "true" : "false")
              << "}" << (trailing_comma ? "," : "") << "\n";
}

} // namespace

int main() {
    const std::array<SyntaxLanguage, 3> langs{
        SyntaxLanguage::cpp,
        SyntaxLanguage::gxml,
        SyntaxLanguage::gcss,
    };

    std::cout << "{\n  \"results\": [\n";
    for (std::size_t i = 0; i < langs.size(); ++i) {
        const auto lang = langs[i];
        const std::string corpus = buildCorpus(lang, 400);
        const auto lex = benchmarkDirectLexical(lang, corpus);
        const auto ts = benchmarkTreeSitter(lang, corpus);
        printMetricsJson("direct_lexical", langName(lang), corpus.size(), lex, true);
        printMetricsJson("tree_sitter", langName(lang), corpus.size(), ts, i + 1 < langs.size());
    }
    std::cout << "  ]\n}\n";
    return 0;
}
