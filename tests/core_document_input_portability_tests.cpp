#include <graphics-ui/core/document.hpp>

#include <array>
#include <iostream>
#include <limits>
#include <thread>

using namespace graphics_ui::core;

namespace {

int fail(const char* expr, int line) {
    std::cerr << "FAIL: " << expr << " at line " << line << "\n";
    return 1;
}

#define CHECK(...)                                             \
    do {                                                       \
        if (!(__VA_ARGS__)) return fail(#__VA_ARGS__, __LINE__); \
    } while (false)

Document makeInputDocument() {
    Document doc;
    auto& root = doc.nodes.emplace_back();
    root.id = "root";
    root.type = DocumentKind::window;
    root.style.width = 240.0;
    root.style.height = 100.0;

    auto& scroller = doc.nodes.emplace_back();
    scroller.id = "scroller";
    scroller.parent = 0;
    scroller.type = DocumentKind::stack_panel;
    scroller.style.width = 240.0;
    scroller.style.height = 100.0;

    auto& box1 = doc.nodes.emplace_back();
    box1.id = "box-a";
    box1.parent = 1;
    box1.type = DocumentKind::text_box;
    box1.text_field = "field_a";
    box1.command = "edit_a";
    box1.style.width = 200.0;
    box1.style.height = 80.0;

    auto& btn = doc.nodes.emplace_back();
    btn.id = "act-btn";
    btn.parent = 1;
    btn.type = DocumentKind::button;
    btn.text = "Go";
    btn.style.width = 120.0;
    btn.style.height = 80.0;

    auto& box2 = doc.nodes.emplace_back();
    box2.id = "box-b";
    box2.parent = 1;
    box2.type = DocumentKind::text_box;
    box2.text_field = "field_b";
    box2.command = "edit_b";
    box2.style.width = 200.0;
    box2.style.height = 80.0;

    return doc;
}

struct InputOutcome {
    std::string field_a;
    std::string field_b;
    std::string clipboard;
    DocumentScrollOffset scroll;
    std::optional<std::string> final_focus;
};

Result<InputOutcome> runPortableInputScenario(bool use_external_host) {
    std::unique_ptr<ComponentTree> ext_tree;
    std::unique_ptr<StateStore> ext_store;
    std::unique_ptr<InputDispatcher> ext_input;

    std::string clipboard_buf = "CLIP";
    unsigned read_calls = 0;
    unsigned write_calls = 0;
    std::optional<StateField> field_a;
    std::optional<StateField> field_b;
    StateStore* store_ptr = nullptr;

    auto setup = [&](StateStore& store) -> Result<DocumentHost> {
        store_ptr = &store;
        auto fa = store.define(StateValue{std::string("A\xed\x95\x9c")}); // "A한" (1 + 3 = 4 bytes)
        auto fb = store.define(StateValue{std::string("B")});
        if (!fa || !fb) return std::unexpected(ErrorCode::invalid_argument);
        field_a = *fa;
        field_b = *fb;
        DocumentHost host;
        host.fields.push_back({"field_a", *field_a});
        host.fields.push_back({"field_b", *field_b});
        host.commands.push_back({"edit_a", DocumentCommand::Edit{[&](std::string_view proposal) -> Result<void> {
            const std::array<StateWrite, 1> w{{*field_a, StateValue{std::string(proposal)}}};
            const auto r = store.transact(w);
            return r ? Result<void>{} : std::unexpected(r.error());
        }}, "field_a"});
        host.commands.push_back({"edit_b", DocumentCommand::Edit{[&](std::string_view proposal) -> Result<void> {
            const std::array<StateWrite, 1> w{{*field_b, StateValue{std::string(proposal)}}};
            const auto r = store.transact(w);
            return r ? Result<void>{} : std::unexpected(r.error());
        }}, "field_b"});
        host.read_clipboard = [&]() -> Result<std::string> {
            ++read_calls;
            return clipboard_buf;
        };
        host.write_clipboard = [&](std::string_view text) -> Result<void> {
            ++write_calls;
            clipboard_buf.assign(text);
            return {};
        };
        return host;
    };

    std::unique_ptr<DocumentSession> session;
    if (use_external_host) {
        auto tr = ComponentTree::create();
        if (!tr) return std::unexpected(tr.error());
        ext_tree = std::move(*tr);
        auto st = StateStore::create(*ext_tree);
        auto in = InputDispatcher::create(*ext_tree);
        if (!st || !in) return std::unexpected(ErrorCode::invalid_argument);
        ext_store = std::move(*st);
        ext_input = std::move(*in);
        auto mounted = DocumentSession::mount(
            makeInputDocument(),
            DocumentMountTarget{ext_tree.get(), ext_input.get(), ext_store.get(), std::nullopt, 0},
            setup);
        if (!mounted) return std::unexpected(mounted.error());
        session = std::move(*mounted);
    } else {
        auto created = DocumentSession::create(makeInputDocument(), setup);
        if (!created) return std::unexpected(created.error());
        session = std::move(*created);
    }

    if (const auto r = session->render(); !r) return std::unexpected(r.error());

    // 1) 포커스 이동 및 조회
    const auto f1 = session->moveFocus(FocusDirection::forward);
    if (!f1 || !f1->has_value()) return std::unexpected(ErrorCode::evaluation_failed);
    const auto id1 = session->focusedId();
    if (!id1 || *id1 != std::optional<std::string>("box-a")) return std::unexpected(ErrorCode::evaluation_failed);

    // 2) UTF-8 그래핌 경계 선택 검증: "A한"은 [0, 1, 4]가 유효, 바이트 2는 무효
    if (session->setSelection("box-a", {0, 2}) != std::unexpected(ErrorCode::invalid_argument))
        return std::unexpected(ErrorCode::evaluation_failed);
    if (!session->setSelection("box-a", {1, 4})) return std::unexpected(ErrorCode::evaluation_failed);
    const auto sel = session->selection("box-a");
    if (!sel || *sel != TextSelection{1, 4}) return std::unexpected(ErrorCode::evaluation_failed);

    // 3) 실제 호스트 클립보드 Copy -> box-b 이동 -> Paste
    if (!session->editText("box-a", {TextEditAction::copy})) return std::unexpected(ErrorCode::evaluation_failed);
    if (write_calls != 1 || clipboard_buf != "\xed\x95\x9c") return std::unexpected(ErrorCode::evaluation_failed);

    if (!session->setFocus(std::string_view("box-b"))) return std::unexpected(ErrorCode::evaluation_failed);
    if (!session->setSelection("box-b", {1, 1})) return std::unexpected(ErrorCode::evaluation_failed);
    if (!session->editText("box-b", {TextEditAction::paste})) return std::unexpected(ErrorCode::evaluation_failed);
    if (read_calls != 1) return std::unexpected(ErrorCode::evaluation_failed);

    // 4) IME 조합(preedit) 격리 및 커밋 + stale edit guard
    const auto token = session->beginComposition("box-b");
    if (!token) return std::unexpected(token.error());
    // 이미 조합 중 중복 시작은 busy
    if (session->beginComposition("box-b") != std::unexpected(ErrorCode::busy))
        return std::unexpected(ErrorCode::evaluation_failed);
    // 조합 업데이트 중에는 모델(StateStore)이 변경되지 않는다.
    if (!session->updateComposition(*token, "\xea\xb8\x80", {0, 3})) // "글"
        return std::unexpected(ErrorCode::evaluation_failed);
    const auto comp = session->composition();
    if (!comp || !comp->has_value() || (*comp)->utf8 != "\xea\xb8\x80")
        return std::unexpected(ErrorCode::evaluation_failed);
    if (std::get<std::string>(*store_ptr->read(*field_b)) != "B\xed\x95\x9c")
        return std::unexpected(ErrorCode::evaluation_failed);

    // 조합 커밋 -> 모델 반영
    const auto committed = session->commitComposition(*token, "\xea\xb8\x80");
    if (!committed || !*committed) return std::unexpected(ErrorCode::evaluation_failed);
    if (std::get<std::string>(*store_ptr->read(*field_b)) != "B\xed\x95\x9c\xea\xb8\x80")
        return std::unexpected(ErrorCode::evaluation_failed);

    // 새 조합 시작 후 포커스를 box-a로 옮기면 이전 조합 토큰은 stale_handle로 거부된다.
    const auto stale_tok = session->beginComposition("box-b");
    if (!stale_tok) return std::unexpected(stale_tok.error());
    if (!session->setFocus(std::string_view("box-a"))) return std::unexpected(ErrorCode::evaluation_failed);
    if (session->updateComposition(*stale_tok, "x", {0, 1}) != std::unexpected(ErrorCode::stale_handle))
        return std::unexpected(ErrorCode::evaluation_failed);
    if (session->commitComposition(*stale_tok, "x") != std::unexpected(ErrorCode::stale_handle))
        return std::unexpected(ErrorCode::evaluation_failed);

    // 5) 휠/스크롤 및 범위 클램프 (viewport=100, content=240 -> max_y=140)
    const auto s1 = session->scroll({20.0, 20.0}, 0.0, 50.0);
    if (!s1 || *s1 != DocumentScrollOffset{0.0, 50.0}) return std::unexpected(ErrorCode::evaluation_failed);
    const auto s2 = session->scroll({20.0, 20.0}, 0.0, 200.0);
    if (!s2 || *s2 != DocumentScrollOffset{0.0, 140.0}) return std::unexpected(ErrorCode::evaluation_failed);
    if (session->scroll({20.0, 20.0}, std::numeric_limits<double>::quiet_NaN(), 0.0) !=
        std::unexpected(ErrorCode::invalid_argument))
        return std::unexpected(ErrorCode::evaluation_failed);

    const auto final_id = session->focusedId();
    if (!final_id) return std::unexpected(final_id.error());

    return InputOutcome{
        std::get<std::string>(*store_ptr->read(*field_a)),
        std::get<std::string>(*store_ptr->read(*field_b)),
        clipboard_buf,
        *s2,
        *final_id,
    };
}

int testStandaloneAndExternalHostParity() {
    const auto standalone = runPortableInputScenario(false);
    CHECK(standalone.has_value());
    const auto external = runPortableInputScenario(true);
    CHECK(external.has_value());

    CHECK(standalone->field_a == external->field_a);
    CHECK(standalone->field_b == external->field_b);
    CHECK(standalone->clipboard == external->clipboard);
    CHECK(standalone->scroll == external->scroll);
    CHECK(standalone->final_focus == external->final_focus);
    CHECK(standalone->field_b == "B\xed\x95\x9c\xea\xb8\x80");
    CHECK(standalone->scroll == DocumentScrollOffset{0.0, 140.0});
    return 0;
}

int testNegativeAndThreadGuards() {
    auto session_res = DocumentSession::create(makeInputDocument(), [](StateStore& store) -> Result<DocumentHost> {
        auto fa = store.define(StateValue{std::string("hello")});
        auto fb = store.define(StateValue{std::string("world")});
        if (!fa || !fb) return std::unexpected(ErrorCode::invalid_argument);
        DocumentHost host;
        host.fields.push_back({"field_a", *fa});
        host.fields.push_back({"field_b", *fb});
        host.commands.push_back({"edit_a", DocumentCommand::Edit{[](std::string_view) -> Result<void> { return {}; }}, "field_a"});
        host.commands.push_back({"edit_b", DocumentCommand::Edit{[](std::string_view) -> Result<void> { return {}; }}, "field_b"});
        return host;
    });
    CHECK(session_res.has_value());
    auto& session = **session_res;

    // 미존재 ID 및 비포커스 상태 가드
    CHECK(session.setFocus(std::string_view("no-such-id")) == std::unexpected(ErrorCode::stale_handle));
    CHECK(session.beginComposition("box-a") == std::unexpected(ErrorCode::stale_handle));
    CHECK(session.setSelection("box-a", {0, 1}) == std::unexpected(ErrorCode::stale_handle));
    CHECK(session.selection("act-btn") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(session.scrollOffset("no-such-id") == std::unexpected(ErrorCode::stale_handle));

    // 취소(cancelComposition)는 모델을 변경하지 않는다.
    CHECK(session.setFocus(std::string_view("box-a")).has_value());
    const auto tok = session.beginComposition("box-a");
    CHECK(tok.has_value());
    CHECK(session.updateComposition(*tok, "abc", {0, 3}).has_value());
    CHECK(session.cancelComposition(*tok).has_value());
    CHECK(session.composition().has_value() && !session.composition()->has_value());
    CHECK(session.cancelComposition(*tok) == std::unexpected(ErrorCode::stale_handle));

    // 소유 스레드 외 접근 거부
    ErrorCode thread_err = ErrorCode::invalid_argument;
    std::thread worker([&]() {
        const auto f = session.focus();
        if (!f) thread_err = f.error();
    });
    worker.join();
    CHECK(thread_err == ErrorCode::wrong_thread);
    return 0;
}

} // namespace

int main() {
    if (testStandaloneAndExternalHostParity() != 0) return 1;
    if (testNegativeAndThreadGuards() != 0) return 1;
    std::cout << "core_document_input_portability_contracts: PASS\n";
    return 0;
}
