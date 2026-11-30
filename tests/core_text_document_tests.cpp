#include <graphics-ui/core/text_document.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <memory_resource>
#include <new>
#include <span>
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

// PMR 할당 추적 및 결정적 OOM 주입용 메모리 리소스.
class TrackingMemoryResource final : public std::pmr::memory_resource {
public:
    explicit TrackingMemoryResource(std::pmr::memory_resource* upstream = std::pmr::new_delete_resource()) noexcept
        : upstream_(upstream) {}

    void failAfter(std::size_t allocations) noexcept {
        fail_enabled_ = true;
        remaining_before_fail_ = allocations;
    }
    void clearFail() noexcept { fail_enabled_ = false; }

    std::size_t liveBytes() const noexcept { return live_bytes_; }
    std::size_t peakBytes() const noexcept { return peak_bytes_; }
    std::size_t totalAllocations() const noexcept { return total_allocs_; }

private:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override {
        if (fail_enabled_) {
            if (remaining_before_fail_ == 0) throw std::bad_alloc();
            --remaining_before_fail_;
        }
        void* ptr = upstream_->allocate(bytes, alignment);
        live_bytes_ += bytes;
        peak_bytes_ = std::max(peak_bytes_, live_bytes_);
        ++total_allocs_;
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
    std::size_t total_allocs_{};
    bool fail_enabled_{};
    std::size_t remaining_before_fail_{};
};

// 독립 기준 행 파서 (\r\n, \n, \r 처리).
std::vector<TextDocumentLineRange> referenceLineRanges(std::string_view text) {
    std::vector<TextDocumentLineRange> ranges;
    std::size_t line_start = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n') {
            ranges.push_back(TextDocumentLineRange{line_start, i, i + 1});
            line_start = i + 1;
        } else if (text[i] == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') {
                ranges.push_back(TextDocumentLineRange{line_start, i, i + 2});
                ++i;
                line_start = i + 1;
            } else {
                ranges.push_back(TextDocumentLineRange{line_start, i, i + 1});
                line_start = i + 1;
            }
        }
    }
    ranges.push_back(TextDocumentLineRange{line_start, text.size(), text.size()});
    return ranges;
}

std::vector<std::string> referenceLinesWithEndings(std::string_view text) {
    const auto ranges = referenceLineRanges(text);
    std::vector<std::string> lines;
    lines.reserve(ranges.size());
    for (const auto& r : ranges) {
        lines.emplace_back(text.substr(r.start, r.end - r.start));
    }
    return lines;
}

void verifyAgainstReference(const TextDocument& doc, std::string_view oracle) {
    CHECK(doc.byteLength() == oracle.size());
    const auto text = doc.fullText();
    CHECK(text.has_value());
    if (text) CHECK(*text == oracle);

    const auto expected_ranges = referenceLineRanges(oracle);
    CHECK(doc.lineCount() == expected_ranges.size());
    for (std::size_t i = 0; i < expected_ranges.size(); ++i) {
        const auto lr = doc.lineRange(i);
        CHECK(lr.has_value());
        if (lr) CHECK(*lr == expected_ranges[i]);
    }
    CHECK(doc.lineRange(expected_ranges.size()) == std::unexpected(ErrorCode::invalid_argument));
}

void verifyFullGraphemeMatch(const TextDocument& doc, std::string_view oracle) {
    const auto whole = textBoundaries(oracle);
    CHECK(whole.has_value());
    if (!whole) return;

    std::vector<std::size_t> stitched_scalars{0};
    std::vector<std::size_t> stitched_graphemes{0};
    for (std::size_t line = 0; line < doc.lineCount(); ++line) {
        const auto lb = doc.lineBoundaries(line, true);
        CHECK(lb.has_value());
        if (!lb) return;
        for (std::size_t k = 1; k < lb->scalars.size(); ++k) stitched_scalars.push_back(lb->scalars[k]);
        for (std::size_t k = 1; k < lb->graphemes.size(); ++k) stitched_graphemes.push_back(lb->graphemes[k]);
    }
    CHECK(stitched_scalars == whole->scalars);
    CHECK(stitched_graphemes == whole->graphemes);
}

std::uint64_t nextRand(std::uint64_t& state) noexcept {
    auto x = (state += 0x9e3779b97f4a7c15ull);
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

// ---------- Test 1: 기본 생성 및 개행 경계 ----------
void testBasicAndLineEndings() {
    TrackingMemoryResource mem;
    {
        // null memory_resource 거부
        CHECK(TextDocument::create("", TextDocumentOptions{16, 1024, nullptr}) ==
              std::unexpected(ErrorCode::invalid_argument));
        // 잘못된 UTF-8 거부
        CHECK(TextDocument::create("\xff\xfe", TextDocumentOptions{16, 1024, &mem}) ==
              std::unexpected(ErrorCode::invalid_argument));

        // 빈 문서
        auto empty = TextDocument::create("", TextDocumentOptions{16, 1024, &mem});
        CHECK(empty.has_value());
        CHECK((*empty)->revision() == 0);
        CHECK((*empty)->byteLength() == 0);
        CHECK((*empty)->lineCount() == 1);
        CHECK((*empty)->lineRange(0) == TextDocumentLineRange{0, 0, 0});
        CHECK((*empty)->lineText(0) == std::string{});
        CHECK((*empty)->lineAtByte(0) == std::size_t{0});
        CHECK((*empty)->lineAtByte(1) == std::unexpected(ErrorCode::invalid_argument));
        CHECK((*empty)->readRange(0, 1) == std::unexpected(ErrorCode::invalid_argument));
        verifyAgainstReference(**empty, "");

        // CRLF 분할·병합 및 단독 CR 처리
        auto doc = TextDocument::create("a\r\nb\rc\n", TextDocumentOptions{64, 65536, &mem});
        CHECK(doc.has_value());
        verifyAgainstReference(**doc, "a\r\nb\rc\n");
        CHECK((*doc)->lineText(0, false) == std::string("a"));
        CHECK((*doc)->lineText(0, true) == std::string("a\r\n"));
        CHECK((*doc)->lineText(1, false) == std::string("b"));
        CHECK((*doc)->lineText(1, true) == std::string("b\r"));
        CHECK((*doc)->lineText(2, false) == std::string("c"));
        CHECK((*doc)->lineText(3, false) == std::string(""));

        // \r과 \n 사이에 'X' 삽입 -> CRLF가 CR + "X\n"으로 분할
        auto r1 = (*doc)->applyEdit(0, TextDocumentEdit{2, 2, "X"});
        CHECK(r1.has_value());
        verifyAgainstReference(**doc, "a\rX\nb\rc\n");

        // 'X' 삭제 -> 다시 \r\n으로 병합
        auto r2 = (*doc)->applyEdit(r1->revision, TextDocumentEdit{2, 3, ""});
        CHECK(r2.has_value());
        verifyAgainstReference(**doc, "a\r\nb\rc\n");

        // \r\n 중 \n만 삭제 -> 단독 \r 유지
        auto r3 = (*doc)->applyEdit(r2->revision, TextDocumentEdit{2, 3, ""});
        CHECK(r3.has_value());
        verifyAgainstReference(**doc, "a\rb\rc\n");

        // \r 뒤에 \n 다시 삽입 -> \r\n 복원
        auto r4 = (*doc)->applyEdit(r3->revision, TextDocumentEdit{2, 2, "\n"});
        CHECK(r4.has_value());
        verifyAgainstReference(**doc, "a\r\nb\rc\n");
    }
    CHECK(mem.liveBytes() == 0);
}

// ---------- Test 2: Unicode 그래핌·좌표 변환 ----------
void testUnicodeGraphemesAndPositions() {
    TrackingMemoryResource mem;
    {
        // ASCII + 결합문자(e + U+0301) + 한글 + ZWJ 가족 이모지 + 국기 + CRLF
        const std::string sample =
            "e\xcc\x81" "\xed\x95\x9c" "\xf0\x9f\x91\xa8\xe2\x80\x8d\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa7"
            "\r\n" "\xf0\x9f\x87\xb0\xf0\x9f\x87\xb7" "Z";
        auto doc = TextDocument::create(sample, TextDocumentOptions{64, 65536, &mem});
        CHECK(doc.has_value());
        verifyAgainstReference(**doc, sample);
        verifyFullGraphemeMatch(**doc, sample);

        // 그래핌 경계:
        // 0: "e\xcc\x81" (3 bytes) -> [0, 3)
        // 3: "한" (3 bytes) -> [3, 6)
        // 6: family ZWJ (18 bytes) -> [6, 24)
        // 24: "\r\n" (2 bytes) -> [24, 26)
        // 26: "🇰🇷" (8 bytes) -> [26, 34)
        // 34: "Z" (1 byte) -> [34, 35)
        CHECK((*doc)->snapToGraphemeBoundary(1) == std::size_t{0});
        CHECK((*doc)->snapToGraphemeBoundary(2) == std::size_t{0});
        CHECK((*doc)->snapToGraphemeBoundary(3) == std::size_t{3});
        CHECK((*doc)->snapToGraphemeBoundary(10) == std::size_t{6});
        CHECK((*doc)->snapToGraphemeBoundary(25) == std::size_t{24}); // \r\n 내부는 \r로 스냅
        CHECK((*doc)->snapToGraphemeBoundary(30) == std::size_t{26}); // 국기 중간은 국기 시작으로 스냅

        CHECK((*doc)->nextGraphemeBoundary(0) == std::size_t{3});
        CHECK((*doc)->nextGraphemeBoundary(3) == std::size_t{6});
        CHECK((*doc)->nextGraphemeBoundary(6) == std::size_t{24});
        CHECK((*doc)->nextGraphemeBoundary(24) == std::size_t{26});
        CHECK((*doc)->nextGraphemeBoundary(26) == std::size_t{34});
        CHECK((*doc)->nextGraphemeBoundary(34) == std::size_t{35});
        CHECK((*doc)->nextGraphemeBoundary(35) == std::size_t{35});

        CHECK((*doc)->previousGraphemeBoundary(35) == std::size_t{34});
        CHECK((*doc)->previousGraphemeBoundary(34) == std::size_t{26});
        CHECK((*doc)->previousGraphemeBoundary(26) == std::size_t{24});
        CHECK((*doc)->previousGraphemeBoundary(24) == std::size_t{6});
        CHECK((*doc)->previousGraphemeBoundary(6) == std::size_t{3});
        CHECK((*doc)->previousGraphemeBoundary(3) == std::size_t{0});
        CHECK((*doc)->previousGraphemeBoundary(0) == std::size_t{0});

        // positionAtByte / byteAtLineColumn 검증
        const auto pos_han = (*doc)->positionAtByte(3);
        CHECK(pos_han.has_value());
        CHECK(*pos_han == TextDocumentPosition{0, 3, 2, 1});
        CHECK((*doc)->byteAtLineColumn(0, 0) == std::size_t{0});
        CHECK((*doc)->byteAtLineColumn(0, 1) == std::size_t{3});
        CHECK((*doc)->byteAtLineColumn(0, 2) == std::size_t{6});
        CHECK((*doc)->byteAtLineColumn(0, 3) == std::size_t{24});
        CHECK((*doc)->byteAtLineColumn(0, 4) == std::unexpected(ErrorCode::invalid_argument));
        CHECK((*doc)->byteAtLineColumn(1, 0) == std::size_t{26});
        CHECK((*doc)->byteAtLineColumn(1, 1) == std::size_t{34});
        CHECK((*doc)->byteAtLineColumn(1, 2) == std::size_t{35});

        // UTF-8 스칼라 중간 오프셋 편집 거부 (한글 바이트 중간 = 4)
        CHECK((*doc)->applyEdit(0, TextDocumentEdit{4, 5, "a"}) == std::unexpected(ErrorCode::invalid_argument));
        CHECK((*doc)->revision() == 0);

        // require_grapheme_boundaries=true 일 때 결합문자/CRLF/ZWJ 중간 편집 거부
        TextDocumentEditOptions grapheme_only;
        grapheme_only.require_grapheme_boundaries = true;
        CHECK((*doc)->applyEdit(0, TextDocumentEdit{1, 3, ""}, grapheme_only) ==
              std::unexpected(ErrorCode::invalid_argument));
        CHECK((*doc)->applyEdit(0, TextDocumentEdit{25, 26, ""}, grapheme_only) ==
              std::unexpected(ErrorCode::invalid_argument));
        CHECK((*doc)->applyEdit(0, TextDocumentEdit{10, 13, ""}, grapheme_only) ==
              std::unexpected(ErrorCode::invalid_argument));
        CHECK((*doc)->revision() == 0);

        // 유효 그래핌 경계 편집은 성공
        auto ok = (*doc)->applyEdit(0, TextDocumentEdit{6, 24, "!"}, grapheme_only);
        CHECK(ok.has_value());
        CHECK(ok->revision == 1);
    }
    CHECK(mem.liveBytes() == 0);
}

// ---------- Test 3: Stale Revision 거부 및 다중 편집 원자성 ----------
void testStaleRevisionAndMultiEdits() {
    TrackingMemoryResource mem;
    {
        auto doc = TextDocument::create("alpha\nbeta\ngamma\ndelta", TextDocumentOptions{64, 65536, &mem});
        CHECK(doc.has_value());

        // 잘못된 revision 거부
        CHECK((*doc)->applyEdit(1, TextDocumentEdit{0, 0, "x"}) == std::unexpected(ErrorCode::stale_handle));
        CHECK((*doc)->undo(1) == std::unexpected(ErrorCode::stale_handle));
        CHECK((*doc)->redo(1) == std::unexpected(ErrorCode::stale_handle));
        // 빈 편집 배열 거부
        CHECK((*doc)->applyEdits(0, {}) == std::unexpected(ErrorCode::invalid_argument));

        // 겹치는 다중 편집 거부 (부분 반영 없음)
        const std::array overlap{TextDocumentEdit{0, 4, "A"}, TextDocumentEdit{3, 5, "B"}};
        CHECK((*doc)->applyEdits(0, overlap) == std::unexpected(ErrorCode::invalid_argument));
        CHECK((*doc)->revision() == 0);
        verifyAgainstReference(**doc, "alpha\nbeta\ngamma\ndelta");

        // 동일 위치 중복 삽입 거부
        const std::array dup_ins{TextDocumentEdit{5, 5, "1"}, TextDocumentEdit{5, 5, "2"}};
        CHECK((*doc)->applyEdits(0, dup_ins) == std::unexpected(ErrorCode::invalid_argument));

        // 두 번째 항목이 잘못된 UTF-8이면 전체 거부
        const std::array bad_utf8{TextDocumentEdit{0, 5, "ALPHA"}, TextDocumentEdit{6, 10, "\xc3\x28"}};
        CHECK((*doc)->applyEdits(0, bad_utf8) == std::unexpected(ErrorCode::invalid_argument));
        CHECK((*doc)->revision() == 0);

        // 비정렬 다중 편집 원자 적용
        const std::array multi{
            TextDocumentEdit{11, 16, "GAMMA\nEXTRA"},
            TextDocumentEdit{0, 5, "ALPHA"},
            TextDocumentEdit{6, 10, "BETA"},
        };
        const auto res = (*doc)->applyEdits(0, multi);
        CHECK(res.has_value());
        CHECK(res->revision == 1);
        CHECK(res->first_changed_line == 0);
        CHECK(res->old_end_line == 3);
        CHECK(res->new_end_line == 4);
        verifyAgainstReference(**doc, "ALPHA\nBETA\nGAMMA\nEXTRA\ndelta");

        // 이전 개정(0)으로 다시 편집 시 stale_handle 거부
        CHECK((*doc)->applyEdit(0, TextDocumentEdit{0, 1, "x"}) == std::unexpected(ErrorCode::stale_handle));

        // 단일 undo로 다중 편집 전체 원복
        const auto undone = (*doc)->undo(1);
        CHECK(undone.has_value());
        CHECK(undone->revision == 2);
        verifyAgainstReference(**doc, "alpha\nbeta\ngamma\ndelta");

        // 단일 redo로 다중 편집 전체 복원
        const auto redone = (*doc)->redo(2);
        CHECK(redone.has_value());
        CHECK(redone->revision == 3);
        verifyAgainstReference(**doc, "ALPHA\nBETA\nGAMMA\nEXTRA\ndelta");
    }
    CHECK(mem.liveBytes() == 0);
}

// ---------- Test 4: 불변 스냅샷 및 압축 ----------
void testSnapshotsAndCompaction() {
    TrackingMemoryResource mem;
    {
        auto doc = TextDocument::create("line0\nline1\n", TextDocumentOptions{64, 256 * 1024, &mem});
        CHECK(doc.has_value());

        const auto snap0_a = (*doc)->snapshot();
        const auto snap0_b = (*doc)->snapshot();
        CHECK(snap0_a.has_value() && snap0_b.has_value());
        CHECK(snap0_a->valid() && snap0_a->revision() == 0);
        CHECK(snap0_a->fullText() == std::string("line0\nline1\n"));

        // 추가 청크 경계(64KiB)를 넘기는 큰 삽입 + 소규모 편집
        const std::string big(70000, 'A');
        const auto r1 = (*doc)->applyEdit(0, TextDocumentEdit{6, 6, big});
        CHECK(r1.has_value());
        const auto snap1 = (*doc)->snapshot();
        CHECK(snap1.has_value());
        CHECK(snap1->revision() == 1);

        const auto r2 = (*doc)->applyEdit(1, TextDocumentEdit{0, 5, "HEAD"});
        CHECK(r2.has_value());
        const auto snap2 = (*doc)->snapshot();
        CHECK(snap2.has_value());

        // 압축 전/후 메모리 및 스냅샷 불변성 검증
        CHECK((*doc)->memoryUsage().added_bytes > 0);
        CHECK((*doc)->compact().has_value());
        const auto usage = (*doc)->memoryUsage();
        CHECK(usage.added_bytes == 0);
        CHECK(usage.added_capacity == 0);
        CHECK(usage.piece_count == 1);
        CHECK((*doc)->revision() == 2);

        // 과거 스냅샷들이 압축 이후에도 완전히 유효함을 검증
        CHECK(snap0_a->revision() == 0 && snap0_a->fullText() == std::string("line0\nline1\n"));
        CHECK(snap0_b->lineCount() == 3 && snap0_b->lineText(1) == std::string("line1"));
        CHECK(snap1->revision() == 1 && snap1->byteLength() == 12 + big.size());
        CHECK(snap2->revision() == 2 && snap2->lineText(0) == std::string("HEAD"));

        // 압축 후에도 Undo/Redo 정상 동작
        const auto u1 = (*doc)->undo(2);
        CHECK(u1.has_value());
        CHECK((*doc)->lineText(0) == std::string("line0"));
        const auto u2 = (*doc)->undo(3);
        CHECK(u2.has_value());
        verifyAgainstReference(**doc, "line0\nline1\n");
        const auto rd = (*doc)->redo(4);
        CHECK(rd.has_value());
        CHECK((*doc)->byteLength() == 12 + big.size());
    }
    CHECK(mem.liveBytes() == 0);
}

// ---------- Test 5: 그룹 Undo/Redo 및 제한된 이력(Bounded History) ----------
void testGroupedUndoAndBoundedHistory() {
    TrackingMemoryResource mem;
    {
        auto doc = TextDocument::create("hello", TextDocumentOptions{3, 4096, &mem});
        CHECK(doc.has_value());

        // 닫히지 않은 그룹 오류 검사
        CHECK((*doc)->endUndoGroup() == std::unexpected(ErrorCode::invalid_argument));

        // 중첩 Undo 그룹: 3번의 편집을 1개의 Undo 단위로 묶음
        CHECK((*doc)->beginUndoGroup().has_value());
        CHECK((*doc)->beginUndoGroup().has_value());
        CHECK((*doc)->undoGroupDepth() == 2);
        CHECK((*doc)->applyEdit(0, TextDocumentEdit{5, 5, " "}).has_value());
        CHECK((*doc)->applyEdit(1, TextDocumentEdit{6, 6, "world"}).has_value());
        // 그룹이 열려 있는 동안 undo/redo는 busy
        CHECK((*doc)->undo(2) == std::unexpected(ErrorCode::busy));
        CHECK((*doc)->endUndoGroup().has_value());
        CHECK((*doc)->undoGroupDepth() == 1);
        CHECK((*doc)->applyEdit(2, TextDocumentEdit{11, 11, "!"}).has_value());
        CHECK((*doc)->endUndoGroup().has_value());
        CHECK((*doc)->undoGroupDepth() == 0);
        verifyAgainstReference(**doc, "hello world!");
        CHECK((*doc)->memoryUsage().undo_groups == 1);

        // 1회 undo로 그룹 전체 원복
        CHECK((*doc)->undo(3).has_value());
        verifyAgainstReference(**doc, "hello");
        CHECK(!(*doc)->canUndo());
        CHECK((*doc)->canRedo());
        CHECK((*doc)->redo(4).has_value());
        verifyAgainstReference(**doc, "hello world!");

        // merge_with_previous & breakUndoGroup
        TextDocumentEditOptions merge_opt;
        merge_opt.merge_with_previous = true;
        // 직전 그룹은 endUndoGroup으로 봉인되어 있으므로 새 그룹으로 시작
        CHECK((*doc)->applyEdit(5, TextDocumentEdit{12, 12, "1"}, merge_opt).has_value());
        CHECK((*doc)->memoryUsage().undo_groups == 2);
        // 미봉인 그룹에 연속 병합
        CHECK((*doc)->applyEdit(6, TextDocumentEdit{13, 13, "2"}, merge_opt).has_value());
        CHECK((*doc)->applyEdit(7, TextDocumentEdit{14, 14, "3"}, merge_opt).has_value());
        CHECK((*doc)->memoryUsage().undo_groups == 2);

        (*doc)->breakUndoGroup();
        CHECK((*doc)->applyEdit(8, TextDocumentEdit{15, 15, "4"}, merge_opt).has_value());
        CHECK((*doc)->memoryUsage().undo_groups == 3);

        // max_undo_groups=3 초과 시 가장 오래된 그룹 축출
        (*doc)->breakUndoGroup();
        CHECK((*doc)->applyEdit(9, TextDocumentEdit{16, 16, "5"}).has_value());
        CHECK((*doc)->memoryUsage().undo_groups == 3);
        verifyAgainstReference(**doc, "hello world!12345");

        // 3회 undo하면 "hello world!"까지 복원되고 그 이전 그룹은 축출되어 undo 불가
        CHECK((*doc)->undo(10).has_value()); // remove 5
        CHECK((*doc)->undo(11).has_value()); // remove 4
        CHECK((*doc)->undo(12).has_value()); // remove 123
        verifyAgainstReference(**doc, "hello world!");
        CHECK(!(*doc)->canUndo());

        (*doc)->clearHistory();
        CHECK((*doc)->memoryUsage().undo_groups == 0);
        CHECK((*doc)->memoryUsage().redo_groups == 0);
        CHECK((*doc)->memoryUsage().history_bytes == 0);
    }

    // max_history_bytes 제한 및 초대형 단일 편집 처리
    {
        auto doc = TextDocument::create("seed", TextDocumentOptions{100, 512, &mem});
        CHECK(doc.has_value());
        std::uint64_t rev = 0;
        for (int i = 0; i < 20; ++i) {
            const auto r = (*doc)->applyEdit(rev, TextDocumentEdit{0, 0, "0123456789abcdef"});
            CHECK(r.has_value());
            rev = r->revision;
            CHECK((*doc)->memoryUsage().history_bytes <= 512);
        }
        // max_history_bytes를 초과하는 단일 삽입 -> 편집은 성공하고 해당 Undo 그룹만 안전하게 드롭
        const std::string huge(1024, 'Z');
        const auto r_huge = (*doc)->applyEdit(rev, TextDocumentEdit{0, 0, huge});
        CHECK(r_huge.has_value());
        CHECK((*doc)->memoryUsage().history_bytes <= 512);
        CHECK((*doc)->memoryUsage().undo_groups == 0);
        CHECK((*doc)->byteLength() == 4 + 20 * 16 + 1024);
    }

    // max_undo_groups = 0 (이력 비활성)
    {
        auto doc = TextDocument::create("abc", TextDocumentOptions{0, 0, &mem});
        CHECK(doc.has_value());
        CHECK((*doc)->applyEdit(0, TextDocumentEdit{3, 3, "def"}).has_value());
        CHECK(!(*doc)->canUndo());
        CHECK((*doc)->memoryUsage().history_bytes == 0);
        verifyAgainstReference(**doc, "abcdef");
    }
    CHECK(mem.liveBytes() == 0);
}

// ---------- Test 6: OOM 주입 시 강한 예외 안전성(완벽한 롤백) ----------
void testOomRollbackGuarantee() {
    TrackingMemoryResource mem;
    {
        // 1) create() OOM 주입
        for (std::size_t k = 0; k < 6; ++k) {
            mem.failAfter(k);
            auto res = TextDocument::create("hello\nworld\r\n한글", TextDocumentOptions{32, 4096, &mem});
            mem.clearFail();
            if (!res) {
                CHECK(res.error() == ErrorCode::out_of_memory);
            } else {
                break;
            }
        }
        CHECK(mem.liveBytes() == 0);

        // 2) applyEdits / undo / redo / snapshot / compact OOM 롤백
        auto doc = TextDocument::create("line1\nline2\nline3\n", TextDocumentOptions{32, 256 * 1024, &mem});
        CHECK(doc.has_value());
        CHECK((*doc)->applyEdit(0, TextDocumentEdit{6, 11, "LINE2"}).has_value());

        const std::string before_text = *(*doc)->fullText();
        const std::uint64_t before_rev = (*doc)->revision();
        const auto before_usage = (*doc)->memoryUsage();

        // applyEdits에서 큰 삽입으로 새 청크·벡터·스텝 할당을 유발하며 매 할당 지점마다 OOM 주입
        const std::string big_insert(70000, 'X');
        const std::array multi_edits{
            TextDocumentEdit{0, 5, "HEAD\nSUB"},
            TextDocumentEdit{12, 17, big_insert},
        };
        bool saw_oom = false;
        for (std::size_t k = 0; k < 20; ++k) {
            mem.failAfter(k);
            auto res = (*doc)->applyEdits(before_rev, multi_edits);
            mem.clearFail();
            if (!res) {
                saw_oom = true;
                CHECK(res.error() == ErrorCode::out_of_memory);
                // 문서 상태가 단 1바이트도 변하지 않았음을 검증
                CHECK((*doc)->revision() == before_rev);
                CHECK(*(*doc)->fullText() == before_text);
                CHECK((*doc)->memoryUsage().undo_groups == before_usage.undo_groups);
                CHECK((*doc)->memoryUsage().redo_groups == before_usage.redo_groups);
                CHECK((*doc)->memoryUsage().history_bytes == before_usage.history_bytes);
                verifyAgainstReference(**doc, before_text);
            } else {
                // 성공한 경우 다음 테스트를 위해 undo로 원복
                CHECK((*doc)->undo(res->revision).has_value());
                break;
            }
        }
        CHECK(saw_oom);

        // snapshot() OOM 주입
        bool snap_oom = false;
        for (std::size_t k = 0; k < 10; ++k) {
            mem.failAfter(k);
            auto snap = (*doc)->snapshot();
            mem.clearFail();
            if (!snap) {
                snap_oom = true;
                CHECK(snap.error() == ErrorCode::out_of_memory);
            } else {
                break;
            }
        }
        CHECK(snap_oom);

        // compact() OOM 주입
        const std::string pre_compact = *(*doc)->fullText();
        const auto pre_compact_rev = (*doc)->revision();
        bool compact_oom = false;
        for (std::size_t k = 0; k < 10; ++k) {
            mem.failAfter(k);
            auto c = (*doc)->compact();
            mem.clearFail();
            if (!c) {
                compact_oom = true;
                CHECK(c.error() == ErrorCode::out_of_memory);
                CHECK((*doc)->revision() == pre_compact_rev);
                verifyAgainstReference(**doc, pre_compact);
            } else {
                break;
            }
        }
        CHECK(compact_oom);
    }
    CHECK(mem.liveBytes() == 0);
}

// ---------- Test 7: 속성 기반(Property-Based) 랜덤 Unicode 차등 퍼징 ----------
void testPropertyBasedRandomUnicode() {
    static constexpr std::array<std::string_view, 16> kSnippets{
        "a",
        "hello",
        "\n",
        "\r\n",
        "\r",
        "line\nbreak",
        "cr\r\nlf\r",
        "\xed\x95\x9c\xea\xb8\x80",                 // 한글
        "\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e",     // 일본어
        "e\xcc\x81",                                // 결합 악센트
        "\xf0\x9f\x91\xa8\xe2\x80\x8d\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa7", // ZWJ 가족
        "\xf0\x9f\x87\xb0\xf0\x9f\x87\xb7",         // 국기
        "\xd8\xa7\xd9\x84\xd8\xb9\xd8\xb1\xd8\xa8\xd9\x8a\xd8\xa9", // RTL 아랍어
        "x\r\ny\rz\n",
        "",
        "   \t  ",
    };

    static constexpr std::array<std::uint64_t, 3> kSeeds{
        0x13020001ull,
        0x9E3779B9ull,
        0xD1B54A32ull,
    };

    for (const auto seed : kSeeds) {
        TrackingMemoryResource mem;
        {
            std::uint64_t rng = seed;
            std::string oracle = "init\r\n한글 e\xcc\x81\rthird\n";
            auto doc = TextDocument::create(oracle, TextDocumentOptions{32, 64 * 1024, &mem});
            CHECK(doc.has_value());

            struct RetainedSnapshot {
                TextDocumentSnapshot snap;
                std::uint64_t rev;
                std::string text;
            };
            std::vector<RetainedSnapshot> snapshots;
            std::vector<std::string> undo_oracle;
            std::vector<std::string> redo_oracle;

            const auto scalarOffsets = [](std::string_view s) {
                std::vector<std::size_t> offs;
                offs.push_back(0);
                for (std::size_t i = 1; i < s.size(); ++i) {
                    if ((static_cast<unsigned char>(s[i]) & 0xc0u) != 0x80u) offs.push_back(i);
                }
                if (!s.empty()) offs.push_back(s.size());
                return offs;
            };

            const auto checkDirtyLines = [&](const std::vector<std::string>& old_lines,
                                             const std::vector<std::string>& new_lines,
                                             const TextDocumentEditResult& res) {
                CHECK(res.first_changed_line < res.old_end_line);
                CHECK(res.first_changed_line < res.new_end_line);
                CHECK(res.old_end_line <= old_lines.size());
                CHECK(res.new_end_line <= new_lines.size());
                for (std::size_t i = 0; i < res.first_changed_line; ++i) {
                    CHECK(old_lines[i] == new_lines[i]);
                }
                const std::size_t old_tail = old_lines.size() - res.old_end_line;
                const std::size_t new_tail = new_lines.size() - res.new_end_line;
                CHECK(old_tail == new_tail);
                for (std::size_t k = 0; k < old_tail; ++k) {
                    CHECK(old_lines[res.old_end_line + k] == new_lines[res.new_end_line + k]);
                }
            };

            for (int step = 0; step < 500; ++step) {
                const auto action = nextRand(rng) % 100;
                const auto old_lines = referenceLinesWithEndings(oracle);
                const auto cur_rev = (*doc)->revision();

                if (action < 55) {
                    // 단일 편집
                    const auto offs = scalarOffsets(oracle);
                    const std::size_t i1 = nextRand(rng) % offs.size();
                    const std::size_t i2 = nextRand(rng) % offs.size();
                    const std::size_t b = offs[std::min(i1, i2)];
                    const std::size_t e = offs[std::max(i1, i2)];
                    const auto snippet = kSnippets[nextRand(rng) % kSnippets.size()];

                    const auto res = (*doc)->applyEdit(cur_rev, TextDocumentEdit{b, e, snippet});
                    CHECK(res.has_value());
                    undo_oracle.push_back(oracle);
                    redo_oracle.clear();
                    oracle.replace(b, e - b, snippet);
                    if (res) checkDirtyLines(old_lines, referenceLinesWithEndings(oracle), *res);
                } else if (action < 75) {
                    // 다중 편집 (2~4개의 비겹침 편집)
                    const auto offs = scalarOffsets(oracle);
                    if (offs.size() >= 6) {
                        const std::size_t count = 2 + (nextRand(rng) % 3);
                        std::vector<std::size_t> picks;
                        picks.reserve(count * 2);
                        for (std::size_t k = 0; k < count * 2; ++k) {
                            picks.push_back(offs[nextRand(rng) % offs.size()]);
                        }
                        std::sort(picks.begin(), picks.end());
                        std::vector<TextDocumentEdit> edits;
                        for (std::size_t k = 0; k + 1 < picks.size(); k += 2) {
                            const std::size_t b = picks[k];
                            const std::size_t e = picks[k + 1];
                            if (!edits.empty() &&
                                (edits.back().end > b || (edits.back().begin == b && edits.back().end == e))) {
                                continue;
                            }
                            edits.push_back(TextDocumentEdit{b, e, kSnippets[nextRand(rng) % kSnippets.size()]});
                        }
                        if (!edits.empty()) {
                            // 입력 순서 섞기
                            std::reverse(edits.begin(), edits.end());
                            const auto res = (*doc)->applyEdits(cur_rev, edits);
                            CHECK(res.has_value());
                            undo_oracle.push_back(oracle);
                            redo_oracle.clear();
                            // oracle에도 우측→좌측 순서로 적용
                            std::sort(edits.begin(), edits.end(), [](const TextDocumentEdit& a, const TextDocumentEdit& b) {
                                return a.begin != b.begin ? a.begin < b.begin : a.end < b.end;
                            });
                            for (auto it = edits.rbegin(); it != edits.rend(); ++it) {
                                oracle.replace(it->begin, it->end - it->begin, it->text);
                            }
                            if (res) checkDirtyLines(old_lines, referenceLinesWithEndings(oracle), *res);
                        }
                    }
                } else if (action < 87 && (*doc)->canUndo()) {
                    const auto res = (*doc)->undo(cur_rev);
                    CHECK(res.has_value());
                    redo_oracle.push_back(oracle);
                    oracle = undo_oracle.back();
                    undo_oracle.pop_back();
                    if (res) checkDirtyLines(old_lines, referenceLinesWithEndings(oracle), *res);
                } else if (action < 95 && (*doc)->canRedo()) {
                    const auto res = (*doc)->redo(cur_rev);
                    CHECK(res.has_value());
                    undo_oracle.push_back(oracle);
                    oracle = redo_oracle.back();
                    redo_oracle.pop_back();
                    if (res) checkDirtyLines(old_lines, referenceLinesWithEndings(oracle), *res);
                } else if (action < 98) {
                    const auto snap = (*doc)->snapshot();
                    CHECK(snap.has_value());
                    if (snap && snapshots.size() < 8) {
                        snapshots.push_back(RetainedSnapshot{*snap, (*doc)->revision(), oracle});
                    }
                } else {
                    CHECK((*doc)->compact().has_value());
                }

                // 매 스텝 불변식 검증
                verifyAgainstReference(**doc, oracle);
                const auto usage = (*doc)->memoryUsage();
                CHECK(usage.undo_groups <= 32);
                CHECK(usage.history_bytes <= 64 * 1024);

                // 주기적 전체 그래핌 및 랜덤 바이트 조회 검증
                if (step % 25 == 0) {
                    verifyFullGraphemeMatch(**doc, oracle);
                    if (!oracle.empty()) {
                        const std::size_t probe = nextRand(rng) % (oracle.size() + 1);
                        const auto line = (*doc)->lineAtByte(probe);
                        CHECK(line.has_value());
                        const auto lr = (*doc)->lineRange(*line);
                        CHECK(lr.has_value());
                        CHECK(probe >= lr->start && probe <= lr->end);
                    }
                }
            }

            // 보존된 모든 과거 스냅샷 검증
            for (const auto& entry : snapshots) {
                CHECK(entry.snap.revision() == entry.rev);
                CHECK(entry.snap.fullText() == entry.text);
                CHECK(entry.snap.lineCount() == referenceLineRanges(entry.text).size());
            }
        }
        CHECK(mem.liveBytes() == 0);
    }
}

} // namespace

int main() {
    testBasicAndLineEndings();
    testUnicodeGraphemesAndPositions();
    testStaleRevisionAndMultiEdits();
    testSnapshotsAndCompaction();
    testGroupedUndoAndBoundedHistory();
    testOomRollbackGuarantee();
    testPropertyBasedRandomUnicode();

    if (g_failures != 0) {
        std::cerr << "Total failures: " << g_failures << '\n';
        return 1;
    }
    std::cout << "core_text_document_contracts: PASS\n";
    return 0;
}
