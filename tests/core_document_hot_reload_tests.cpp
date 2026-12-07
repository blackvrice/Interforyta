#include <graphics-ui/core/document.hpp>

#include <array>
#include <iostream>
#include <thread>
#include <utility>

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

Document makeReloadDoc(std::string banner_text, bool add_badge) {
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

    auto& banner = doc.nodes.emplace_back();
    banner.id = "banner";
    banner.parent = 1;
    banner.type = DocumentKind::text_block;
    banner.text = std::move(banner_text);
    banner.style.width = 200.0;
    banner.style.height = 30.0;

    if (add_badge) {
        auto& badge = doc.nodes.emplace_back();
        badge.id = "status-badge";
        badge.parent = 1;
        badge.type = DocumentKind::text_block;
        badge.text = "Live v2";
        badge.style.width = 120.0;
        badge.style.height = 30.0;
    }

    auto& input = doc.nodes.emplace_back();
    input.id = "input-box";
    input.parent = 1;
    input.type = DocumentKind::text_box;
    input.text_field = "draft";
    input.command = "edit_draft";
    input.style.width = 200.0;
    input.style.height = 60.0;

    auto& btn = doc.nodes.emplace_back();
    btn.id = "save-btn";
    btn.parent = 1;
    btn.type = DocumentKind::button;
    btn.text = "Save";
    btn.style.width = 120.0;
    btn.style.height = 60.0;
    return doc;
}

int testLiveReloadPreservesIdentityFocusImeScrollAndState() {
    StateStore* store_ptr = nullptr;
    std::optional<StateField> draft_field;
    auto session_res = DocumentSession::create(makeReloadDoc("v1", false), [&](StateStore& store) -> Result<DocumentHost> {
        store_ptr = &store;
        auto df = store.define(StateValue{std::string("AB")});
        if (!df) return std::unexpected(df.error());
        draft_field = *df;
        DocumentHost host;
        host.fields.push_back({"draft", *draft_field});
        host.commands.push_back({"edit_draft", DocumentCommand::Edit{[&](std::string_view proposal) -> Result<void> {
            const std::array<StateWrite, 1> w{{*draft_field, StateValue{std::string(proposal)}}};
            const auto r = store.transact(w);
            return r ? Result<void>{} : std::unexpected(r.error());
        }}, "draft"});
        return host;
    });
    CHECK(session_res.has_value());
    auto& session = **session_res;
    CHECK(session.reloadVersion() == 1);
    CHECK(session.render().has_value());

    const auto old_input_handle = session.find("input-box");
    const auto old_btn_handle = session.find("save-btn");
    CHECK(old_input_handle.has_value() && old_input_handle->has_value());
    CHECK(old_btn_handle.has_value() && old_btn_handle->has_value());

    // 포커스, 선택, IME 조합, 스크롤 설정
    CHECK(session.setFocus(std::string_view("input-box")).has_value());
    CHECK(session.setSelection("input-box", {1, 2}).has_value());
    const auto tok = session.beginComposition("input-box");
    CHECK(tok.has_value());
    CHECK(session.updateComposition(*tok, "\xed\x95\x9c", {0, 3}).has_value()); // "한"
    const auto scrolled = session.scroll({20.0, 20.0}, 0.0, 40.0);
    CHECK(scrolled.has_value() && *scrolled == DocumentScrollOffset{0.0, 40.0});

    // v2 Hot Reload 실행
    const auto reloaded = session.reload(2, makeReloadDoc("v2", true));
    CHECK(reloaded.has_value());
    CHECK(reloaded->applied_version == 2);
    CHECK(session.reloadVersion() == 2);
    CHECK(reloaded->preserved_node_count == 5);
    CHECK(reloaded->focus_preserved);
    CHECK(reloaded->composition_preserved);

    // 기존 노드 핸들 identity, 포커스, 선택, 스크롤, IME 조합이 모두 유지되었는지 검증
    CHECK(*session.find("input-box") == *old_input_handle);
    CHECK(*session.find("save-btn") == *old_btn_handle);
    CHECK(session.find("status-badge").has_value() && session.find("status-badge")->has_value());
    CHECK(session.focusedId().has_value() && *session.focusedId() == std::optional<std::string>("input-box"));
    CHECK(session.selection("input-box") == TextSelection{1, 2});
    CHECK(session.scrollOffset("scroller") == DocumentScrollOffset{0.0, 40.0});
    // 되살린 스크롤이 reload 의 첫 프레임 배치에 바로 반영된다(banner 는 scroller 의 첫 자식).
    const auto reload_scroller = session.resolvedBounds("scroller");
    const auto reload_banner = session.resolvedBounds("banner");
    CHECK(reload_scroller.has_value() && reload_banner.has_value());
    CHECK(reload_banner->y == reload_scroller->y - 40.0);

    const auto comp_after = session.composition();
    CHECK(comp_after.has_value() && comp_after->has_value());
    CHECK((*comp_after)->token == *tok && (*comp_after)->utf8 == "\xed\x95\x9c");

    // Hot Reload 이후에도 기존 IME 토큰으로 커밋이 정상 동작한다("A" + "한"으로 selection [1,2] "B" 대체 -> "A한").
    const auto committed = session.commitComposition(*tok, "\xed\x95\x9c");
    CHECK(committed.has_value() && *committed);
    CHECK(std::get<std::string>(*store_ptr->read(*draft_field)) == "A\xed\x95\x9c");

    // DisplayList에 v2 배너와 새 배지가 반영되었는지 검증
    const auto visibleTexts = [&]() {
        std::pair<bool, bool> seen{};
        MockRenderer mock;
        if (!mock.replay(session.display()).has_value()) return seen;
        for (const auto& draw : mock.recording()->draws()) {
            if (const auto* text = std::get_if<DrawText>(&draw.command)) {
                if (text->utf8 == "v2") seen.first = true;
                if (text->utf8 == "Live v2") seen.second = true;
            }
        }
        return seen;
    };
    // 되살린 스크롤 40 에서는 30 높이 배너가 뷰포트 위로 밀려 잘리고 배지만 보인다.
    const auto scrolled_texts = visibleTexts();
    CHECK(!scrolled_texts.first && scrolled_texts.second);
    CHECK(session.setScrollOffset("scroller", {0.0, 0.0}) == DocumentScrollOffset{0.0, 0.0});
    CHECK(session.render().has_value());
    const auto top_texts = visibleTexts();
    CHECK(top_texts.first && top_texts.second);

    // Stale candidate (<= 2) 거부 및 직전 프레임/버전 보존
    CHECK(session.reload(2, makeReloadDoc("stale", false)) == std::unexpected(ErrorCode::stale_handle));
    CHECK(session.reload(1, makeReloadDoc("stale", false)) == std::unexpected(ErrorCode::stale_handle));
    CHECK(session.reloadVersion() == 2);

    // Invalid candidate (없는 필드 바인딩) -> 직전 정상 프레임·버전·포커스·상태 완전 보존
    const auto prev_box_count = session.layout().boxes().size();
    Document broken = makeReloadDoc("broken", false);
    broken.nodes[3].text_field = "nonexistent_field";
    CHECK(session.reload(3, std::move(broken)) == std::unexpected(ErrorCode::invalid_argument));
    CHECK(session.reloadVersion() == 2);
    CHECK(session.layout().boxes().size() == prev_box_count);
    CHECK(*session.focusedId() == std::optional<std::string>("input-box"));
    CHECK(std::get<std::string>(*store_ptr->read(*draft_field)) == "A\xed\x95\x9c");

    // Invalid -> Fix 복구 (v4)
    const auto fixed = session.reload(4, makeReloadDoc("v4-fixed", false));
    CHECK(fixed.has_value() && fixed->applied_version == 4);
    CHECK(session.reloadVersion() == 4);
    CHECK(session.find("status-badge").has_value() && !session.find("status-badge")->has_value());

    return 0;
}

int testExternalHostReloadPreservesHostNodes() {
    auto tree_res = ComponentTree::create();
    CHECK(tree_res.has_value());
    auto& tree = **tree_res;
    const std::array<ComponentSpec, 3> host_specs{{
        {std::nullopt, 500, 1},
        {std::size_t{0}, 501, 2},
        {std::size_t{0}, 502, 3},
    }};
    CHECK(tree.commit(host_specs).has_value());
    const auto snap0 = tree.snapshot();
    CHECK(snap0.has_value() && snap0->components.size() == 3);
    const auto host_root = snap0->components[0].handle;
    const auto host_sidebar = snap0->components[1].handle;
    const auto host_slot = snap0->components[2].handle;

    auto store_res = StateStore::create(tree);
    auto input_res = InputDispatcher::create(tree);
    CHECK(store_res.has_value() && input_res.has_value());

    auto session_res = DocumentSession::mount(
        makeReloadDoc("host-v1", false),
        DocumentMountTarget{&tree, input_res->get(), store_res->get(), host_slot, 0},
        [](StateStore& store) -> Result<DocumentHost> {
            auto df = store.define(StateValue{std::string("ok")});
            if (!df) return std::unexpected(df.error());
            DocumentHost host;
            host.fields.push_back({"draft", *df});
            host.commands.push_back({"edit_draft", DocumentCommand::Edit{[](std::string_view) -> Result<void> {
                return {};
            }}, "draft"});
            return host;
        });
    CHECK(session_res.has_value());
    auto& session = **session_res;
    CHECK(session.render().has_value());

    const auto reloaded = session.reload(2, makeReloadDoc("host-v2", true));
    CHECK(reloaded.has_value() && reloaded->applied_version == 2 && reloaded->preserved_node_count == 5);

    // 외부 C++ 호스트 노드 3개의 핸들 identity가 그대로 유지되어야 한다.
    const auto snap1 = tree.snapshot();
    CHECK(snap1.has_value() && snap1->components.size() == 9); // host(3) + v2(6)
    CHECK(snap1->components[0].handle == host_root);
    CHECK(snap1->components[1].handle == host_sidebar);
    CHECK(snap1->components[2].handle == host_slot);

    return 0;
}

} // namespace

int main() {
    if (testLiveReloadPreservesIdentityFocusImeScrollAndState() != 0) return 1;
    if (testExternalHostReloadPreservesHostNodes() != 0) return 1;
    std::cout << "core_document_hot_reload_contracts: PASS\n";
    return 0;
}
