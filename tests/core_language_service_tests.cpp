#include <graphics-ui/core/language_service.hpp>

#include <clocale>
#include <iostream>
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

void testUtf8Utf16PositionConversion() {
    // Line 0: "a한😀b\r\n" -> 'a'(1B, 1 u16), '한'(3B, 1 u16), '😀'(4B, 2 u16), 'b'(1B, 1 u16)
    // Line 1: "end"
    const std::string text = "a\xed\x95\x9c\xf0\x9f\x98\x80" "b\r\nend";
    auto doc = TextDocument::create(text);
    CHECK(doc.has_value());

    CHECK(utf8ByteToLspPosition(**doc, 0) == LspPosition{0, 0});
    CHECK(utf8ByteToLspPosition(**doc, 1) == LspPosition{0, 1}); // '한' 시작
    CHECK(utf8ByteToLspPosition(**doc, 4) == LspPosition{0, 2}); // '😀' 시작
    CHECK(utf8ByteToLspPosition(**doc, 8) == LspPosition{0, 4}); // 'b' 시작 (서로게이트 페어 +2)
    CHECK(utf8ByteToLspPosition(**doc, 9) == LspPosition{0, 5}); // '\r'
    CHECK(utf8ByteToLspPosition(**doc, 11) == LspPosition{1, 0}); // "end" 시작

    CHECK(lspPositionToUtf8Byte(**doc, LspPosition{0, 0}) == std::size_t{0});
    CHECK(lspPositionToUtf8Byte(**doc, LspPosition{0, 1}) == std::size_t{1});
    CHECK(lspPositionToUtf8Byte(**doc, LspPosition{0, 2}) == std::size_t{4});
    CHECK(lspPositionToUtf8Byte(**doc, LspPosition{0, 3}) == std::size_t{4}); // 서로게이트 중간 -> 시작 스냅
    CHECK(lspPositionToUtf8Byte(**doc, LspPosition{0, 4}) == std::size_t{8});
    CHECK(lspPositionToUtf8Byte(**doc, LspPosition{0, 99}) == std::size_t{9}); // 행 끝 클램프
    CHECK(lspPositionToUtf8Byte(**doc, LspPosition{1, 2}) == std::size_t{13});
    CHECK(lspPositionToUtf8Byte(**doc, LspPosition{9, 0}) == std::unexpected(ErrorCode::invalid_argument));
}

void testLspFrameDecoder() {
    auto f1 = encodeLspFrame("{\"jsonrpc\":\"2.0\",\"id\":1}");
    auto f2 = encodeLspFrame("{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":null}");
    CHECK(f1.has_value() && f2.has_value());
    CHECK(encodeLspFrame("") == std::unexpected(ErrorCode::invalid_argument));

    const std::string combined = *f1 + *f2;
    LspFrameDecoder decoder;
    std::vector<std::string> decoded;
    // 1바이트씩 스트리밍 공급하여 분할 재조립 검증
    for (char ch : combined) {
        auto res = decoder.feed(std::span<const char>(&ch, 1));
        CHECK(res.has_value());
        if (res) {
            for (auto& msg : *res) decoded.push_back(std::move(msg));
        }
    }
    CHECK(decoded.size() == 2);
    CHECK(decoded[0] == "{\"jsonrpc\":\"2.0\",\"id\":1}");
    CHECK(decoded[1] == "{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":null}");
    CHECK(decoder.bufferedBytes() == 0);

    // 잘못된 헤더 / 크기 초과 거부
    LspFrameDecoder bad;
    const std::string missing_len = "Content-Type: application/json\r\n\r\n{}";
    CHECK(bad.feed(missing_len) == std::unexpected(ErrorCode::invalid_argument));

    LspFrameDecoder huge;
    const std::string too_big = "Content-Length: 99999999\r\n\r\n";
    CHECK(huge.feed(too_big) == std::unexpected(ErrorCode::limit_exceeded));
}

void testFakeLspTranscriptStaleAndCancellation() {
    auto session = LspClientSession::create();
    CHECK(session.has_value());
    CHECK((*session)->state() == LspSessionState::created);

    // 1) initialize 핸드셰이크
    const auto init_id = (*session)->initialize("file:///workspace", "GraphicsUI-Test");
    CHECK(init_id.has_value() && *init_id == 1);
    CHECK((*session)->state() == LspSessionState::initializing);
    const std::string out_init = (*session)->takeOutgoing();
    CHECK(out_init.find("\"method\":\"initialize\"") != std::string::npos);

    const auto init_reply = encodeLspFrame(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"serverInfo\":{\"name\":\"FakeClangd\"},"
        "\"capabilities\":{\"completionProvider\":{},\"hoverProvider\":true,\"definitionProvider\":true}}}");
    CHECK(init_reply.has_value());
    const auto init_events = (*session)->feedIncoming(*init_reply);
    CHECK(init_events.has_value() && init_events->size() == 1);
    CHECK((*session)->state() == LspSessionState::running);
    if (init_events && !init_events->empty()) {
        const auto* info = std::get_if<LspServerInitialized>(&init_events->front());
        CHECK(info != nullptr);
        if (info) {
            CHECK(info->server_name == "FakeClangd");
            CHECK(info->completion_supported && info->hover_supported && info->definition_supported);
        }
    }
    // initialized 알림이 자동 큐잉되었는지 확인
    const std::string out_inited = (*session)->takeOutgoing();
    CHECK(out_inited.find("\"method\":\"initialized\"") != std::string::npos);

    // 2) 문서 열기 및 버전형 진단 수신 + stale 진단 무시
    auto doc = TextDocument::create("int main() { return 0; }\n");
    CHECK(doc.has_value());
    const std::string uri = "file:///workspace/main.cpp";
    CHECK((*session)->openDocument(uri, "cpp", **doc).has_value());
    CHECK((*session)->takeOutgoing().find("\"method\":\"textDocument/didOpen\"") != std::string::npos);

    // rev 0 정상 진단
    const auto diag_ok = encodeLspFrame(
        "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/publishDiagnostics\",\"params\":{"
        "\"uri\":\"file:///workspace/main.cpp\",\"version\":0,\"diagnostics\":["
        "{\"range\":{\"start\":{\"line\":0,\"character\":4},\"end\":{\"line\":0,\"character\":8}},"
        "\"severity\":2,\"code\":\"W001\",\"source\":\"clangd\",\"message\":\"unused\"}]}}");
    const auto ev_diag = (*session)->feedIncoming(*diag_ok);
    CHECK(ev_diag.has_value() && ev_diag->size() == 1);
    if (ev_diag && !ev_diag->empty()) {
        const auto* d = std::get_if<VersionedDiagnostics>(&ev_diag->front());
        CHECK(d != nullptr && d->revision == 0 && d->items.size() == 1);
        if (d) CHECK(validateDiagnostics(**doc, *d).has_value());
    }

    // rev 0에서 자동완성/정의/호버 요청 발송
    const auto comp_id = (*session)->requestCompletion(uri, 0, LspPosition{0, 10});
    const auto def_id = (*session)->requestDefinition(uri, 0, LspPosition{0, 4});
    const auto hover_id = (*session)->requestHover(uri, 0, LspPosition{0, 4});
    CHECK(comp_id.has_value() && def_id.has_value() && hover_id.has_value());
    // 잘못된 revision 요청은 즉시 stale_handle 거부
    CHECK((*session)->requestCompletion(uri, 99, LspPosition{0, 0}) == std::unexpected(ErrorCode::stale_handle));
    (void)(*session)->takeOutgoing();

    // 명시적 요청 취소 (hover_id)
    CHECK((*session)->cancelRequest(*hover_id).has_value());
    const std::string out_cancel = (*session)->takeOutgoing();
    CHECK(out_cancel.find("\"method\":\"$/cancelRequest\"") != std::string::npos);

    // 3) 문서 편집(rev 0 -> rev 1) -> changeDocument가 미완료 rev 0 요청(comp_id, def_id) 자동 취소
    const auto ed = (*doc)->applyEdit(0, TextDocumentEdit{20, 21, "42"});
    CHECK(ed.has_value() && ed->revision == 1);
    CHECK((*session)->changeDocument(uri, **doc).has_value());
    const std::string out_change = (*session)->takeOutgoing();
    CHECK(out_change.find("\"method\":\"$/cancelRequest\"") != std::string::npos);
    CHECK(out_change.find("\"method\":\"textDocument/didChange\"") != std::string::npos);

    // rev 0의 stale 진단과 취소된 rev 0 응답들이 늦게 도착 -> 전부 무시되어야 함!
    const auto late_replies =
        *encodeLspFrame("{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/publishDiagnostics\",\"params\":{\"uri\":\"file:///workspace/main.cpp\",\"version\":0,\"diagnostics\":[]}}") +
        *encodeLspFrame("{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(*comp_id) + ",\"result\":[{\"label\":\"stale_item\"}]}") +
        *encodeLspFrame("{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(*def_id) + ",\"result\":[{\"uri\":\"file:///workspace/main.cpp\",\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":0,\"character\":3}}}]}") +
        *encodeLspFrame("{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(*hover_id) + ",\"result\":{\"contents\":\"stale hover\"}}");
    const auto ev_late = (*session)->feedIncoming(late_replies);
    CHECK(ev_late.has_value() && ev_late->empty());
    const auto stats = (*session)->stats();
    CHECK(stats.stale_diagnostics_ignored == 1);
    CHECK(stats.cancelled_replies_ignored == 3);
    CHECK(stats.cancellations_sent == 3);

    // 4) rev 1에서 새 자동완성/정의 요청 -> 정상 수신 및 validate 통과
    const auto comp1 = (*session)->requestCompletion(uri, 1, LspPosition{0, 10});
    const auto def1 = (*session)->requestDefinition(uri, 1, LspPosition{0, 4});
    CHECK(comp1.has_value() && def1.has_value());
    (void)(*session)->takeOutgoing();

    const auto fresh_replies =
        *encodeLspFrame("{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(*comp1) +
                        ",\"result\":{\"isIncomplete\":false,\"items\":[{\"label\":\"TextDocument\",\"detail\":\"class\",\"kind\":7}]}}") +
        *encodeLspFrame("{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(*def1) +
                        ",\"result\":{\"uri\":\"file:///workspace/include/text_document.hpp\",\"range\":{\"start\":{\"line\":120,\"character\":6},\"end\":{\"line\":120,\"character\":18}}}}");
    const auto ev_fresh = (*session)->feedIncoming(fresh_replies);
    CHECK(ev_fresh.has_value() && ev_fresh->size() == 2);
    if (ev_fresh && ev_fresh->size() == 2) {
        const auto* cl = std::get_if<VersionedCompletionList>(&(*ev_fresh)[0]);
        const auto* nv = std::get_if<VersionedNavigationResult>(&(*ev_fresh)[1]);
        CHECK(cl != nullptr && cl->revision == 1 && cl->items.size() == 1 && cl->items[0].label == "TextDocument");
        CHECK(nv != nullptr && nv->revision == 1 && nv->locations.size() == 1);
        if (cl) CHECK(validateCompletion(**doc, *cl).has_value());
        if (nv) CHECK(validateNavigation(**doc, *nv).has_value());

        // 문서가 rev 2로 진행하면 rev 1 결과는 stale_handle 거부
        CHECK((*doc)->applyEdit(1, TextDocumentEdit{0, 0, "// "}).has_value());
        if (cl) CHECK(validateCompletion(**doc, *cl) == std::unexpected(ErrorCode::stale_handle));
        if (nv) CHECK(validateNavigation(**doc, *nv) == std::unexpected(ErrorCode::stale_handle));
    }

    // 5) shutdown -> exit
    const auto sd = (*session)->shutdown();
    CHECK(sd.has_value());
    CHECK((*session)->state() == LspSessionState::shutting_down);
    CHECK((*session)->exit().has_value());
    CHECK((*session)->state() == LspSessionState::exited);
    CHECK((*session)->exit() == std::unexpected(ErrorCode::closed));
}

// JSON 수: 부동소수는 로케일과 무관하게 정확히 읽고, RFC 8259 밖의 모양·범위 밖 값은 거부한다.
// (부동소수 std::from_chars 가 없는 표준 라이브러리에서는 C 로케일 strtod_l 경로 — 같은 판정이어야 한다.)
void testJsonNumbersAreLocaleIndependentAndStrict() {
    // 전역 C 로케일의 소수점을 ',' 로 바꿀 수 있으면 바꿔서 확인한다(없으면 기본 로케일로만).
    const char* current = std::setlocale(LC_NUMERIC, nullptr);
    const std::string previous_locale = current ? current : "C";
    for (const char* name : {"de_DE.UTF-8", "de_DE.utf8", "German_Germany.1252", "de-DE"})
        if (std::setlocale(LC_NUMERIC, name) != nullptr) break;

    auto session = LspClientSession::create();
    CHECK(session.has_value());
    CHECK((*session)->initialize("file:///workspace", "GraphicsUI-Test").has_value());
    (void)(*session)->takeOutgoing();
    const auto init_reply = encodeLspFrame("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"capabilities\":{}}}");
    CHECK(init_reply.has_value() && (*session)->feedIncoming(*init_reply).has_value());
    auto doc = TextDocument::create("int main() { return 0; }\n");
    CHECK(doc.has_value());
    CHECK((*session)->openDocument("file:///workspace/n.cpp", "cpp", **doc).has_value());
    (void)(*session)->takeOutgoing();

    const auto floats = encodeLspFrame(
        "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/publishDiagnostics\",\"params\":{"
        "\"uri\":\"file:///workspace/n.cpp\",\"version\":0,\"diagnostics\":["
        "{\"range\":{\"start\":{\"line\":0.0,\"character\":4.75},\"end\":{\"line\":0E0,\"character\":8.0e0}},"
        "\"severity\":2.5,\"code\":1.25e1,\"message\":\"m\",\"ratio\":-1.5E-3}]}}");
    CHECK(floats.has_value());
    const auto events = (*session)->feedIncoming(*floats);
    CHECK(events.has_value() && events->size() == 1);
    if (events && events->size() == 1) {
        const auto* diags = std::get_if<VersionedDiagnostics>(&events->front());
        CHECK(diags != nullptr && diags->items.size() == 1);
        if (diags && diags->items.size() == 1) {
            const auto& item = diags->items.front();
            CHECK(item.range == LspRange{{0, 4}, {0, 8}});
            CHECK(item.severity == DiagnosticSeverity::warning);
            CHECK(item.code == "12");
        }
    }

    for (const char* bad : {"1.", "-", "1e", "1e+", "-.5", "1e999", "-1E400"}) {
        const auto frame = encodeLspFrame(std::string("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":{\"n\":") + bad + "}}");
        CHECK(frame.has_value());
        CHECK((*session)->feedIncoming(*frame) == std::unexpected(ErrorCode::invalid_argument));
    }

    std::setlocale(LC_NUMERIC, previous_locale.c_str());
}

} // namespace

int main() {
    testUtf8Utf16PositionConversion();
    testLspFrameDecoder();
    testFakeLspTranscriptStaleAndCancellation();
    testJsonNumbersAreLocaleIndependentAndStrict();

    if (g_failures != 0) {
        std::cerr << "Total failures: " << g_failures << '\n';
        return 1;
    }
    std::cout << "core_language_service_contracts: PASS\n";
    return 0;
}
