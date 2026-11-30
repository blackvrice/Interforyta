#include <graphics-ui/core/application_host.hpp>
#include <graphics-ui/core/document.hpp>

#include <array>
#include <iostream>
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

Document makePanelDocument(std::string prefix, bool with_input = true) {
    Document doc;
    auto& root = doc.nodes.emplace_back();
    root.id = prefix + "-root";
    root.type = DocumentKind::window;
    root.style.width = 240.0;
    root.style.height = 120.0;

    auto& slot = doc.nodes.emplace_back();
    slot.id = prefix + "-slot";
    slot.parent = 0;
    slot.type = DocumentKind::panel;

    if (with_input) {
        auto& btn = doc.nodes.emplace_back();
        btn.id = prefix + "-btn";
        btn.parent = 1;
        btn.type = DocumentKind::button;
        btn.text = "Apply";
        btn.command = "on_apply";
        btn.style.width = 100.0;
        btn.style.height = 30.0;

        auto& box = doc.nodes.emplace_back();
        box.id = prefix + "-box";
        box.parent = 1;
        box.type = DocumentKind::text_box;
        box.text_field = "shared_text";
        box.command = "on_edit";
        box.style.width = 160.0;
        box.style.height = 28.0;
    }
    return doc;
}

int testMixedHostMountAndIdentityPreservation() {
    auto app_res = ApplicationHost::create();
    CHECK(app_res.has_value());
    auto& app = **app_res;

    auto win_res = app.openWindow({640, 480, 1.0, false}, {});
    CHECK(win_res.has_value());
    auto ctx_res = app.context(*win_res);
    CHECK(ctx_res.has_value());
    auto& tree = ctx_res->tree;
    auto& input = ctx_res->input;
    auto store_res = StateStore::create(tree);
    CHECK(store_res.has_value());
    auto& store = **store_res;

    // C++ 호스트 트리: host_root -> [cpp_btn, gxml_slot]
    const std::array<ComponentSpec, 3> host_specs{{
        {std::nullopt, 100, 1},
        {std::size_t{0}, 101, 2},
        {std::size_t{0}, 102, 3},
    }};
    CHECK(tree.commit(host_specs).has_value());
    const auto before_snap = tree.snapshot();
    CHECK(before_snap.has_value() && before_snap->components.size() == 3);
    const auto host_root = before_snap->components[0].handle;
    const auto cpp_btn_handle = before_snap->components[1].handle;
    const auto gxml_slot = before_snap->components[2].handle;

    // 호스트 C++ 버튼 연결
    Button cpp_button(input, cpp_btn_handle);
    CHECK(cpp_button.setEnabled(true).has_value());
    unsigned cpp_clicks = 0;
    CHECK(input.setHandler(cpp_btn_handle, [&](const RoutedEvent& ev) noexcept -> EventReply {
        const auto act = cpp_button.handle(ev);
        if (act && act->activated) ++cpp_clicks;
        return act ? act->reply : EventReply{};
    }).has_value());

    // 공유 StateStore 필드 등록
    const auto shared_text = store.define(StateValue{std::string("init")});
    CHECK(shared_text.has_value());

    unsigned gxml_clicks = 0;
    auto doc = makePanelDocument("child", true);
    auto session_res = DocumentSession::mount(
        std::move(doc),
        DocumentMountTarget{&tree, &input, &store, gxml_slot, 0},
        [&](StateStore& s) -> Result<DocumentHost> {
            if (&s != &store) return std::unexpected(ErrorCode::invalid_argument);
            DocumentHost h;
            h.fields.push_back({"shared_text", *shared_text});
            h.commands.push_back({"on_apply", DocumentCommand::Invoke{[&]() -> Result<void> {
                ++gxml_clicks;
                const std::array<StateWrite, 1> writes{{*shared_text, StateValue{std::string("applied")}}};
                const auto r = store.transact(writes);
                if (!r) return std::unexpected(r.error());
                return {};
            }}, ""});
            h.commands.push_back({"on_edit", DocumentCommand::Edit{[&](std::string_view proposal) -> Result<void> {
                const std::array<StateWrite, 1> writes{{*shared_text, StateValue{std::string(proposal)}}};
                const auto r = store.transact(writes);
                if (!r) return std::unexpected(r.error());
                return {};
            }}, "shared_text"});
            return h;
        });
    CHECK(session_res.has_value());
    auto& session = **session_res;
    CHECK(session.isMounted());
    CHECK(session.isExternalHost());
    CHECK(session.hostParent() == std::optional<ComponentHandle>(gxml_slot));

    // 기존 C++ 호스트 노드들의 핸들 identity가 완전히 보존되어야 한다.
    const auto after_snap = tree.snapshot();
    CHECK(after_snap.has_value() && after_snap->components.size() == 7);
    CHECK(after_snap->components[0].handle == host_root);
    CHECK(after_snap->components[1].handle == cpp_btn_handle);
    CHECK(after_snap->components[2].handle == gxml_slot);
    CHECK(tree.resolve(host_root).has_value());
    CHECK(tree.resolve(cpp_btn_handle).has_value());
    CHECK(tree.resolve(gxml_slot).has_value());

    // GXML 세션 렌더링·포인터/편집 입력 및 C++ 버튼 동시 동작 확인
    CHECK(session.render().has_value());
    const auto gxml_btn_handle = session.find("child-btn");
    CHECK(gxml_btn_handle.has_value() && gxml_btn_handle->has_value());
    CHECK(tree.resolve(**gxml_btn_handle).has_value());

    // GXML 버튼 클릭(좌표 10, 10) -> 공유 StateStore 갱신
    CHECK(session.pointer({PointerAction::down, 1, 10.0, 10.0, PointerButton::primary}).has_value());
    CHECK(session.pointer({PointerAction::up, 1, 10.0, 10.0, PointerButton::primary}).has_value());
    CHECK(gxml_clicks == 1);
    const auto after_click = store.read(*shared_text);
    CHECK(after_click.has_value() && std::get<std::string>(*after_click) == "applied");

    // GXML 텍스트 편집 -> 공유 StateStore 갱신
    const auto gxml_box_handle = session.find("child-box");
    CHECK(gxml_box_handle.has_value() && gxml_box_handle->has_value());
    CHECK(input.setFocus(*gxml_box_handle).has_value());
    const auto edited = session.editText("child-box", TextEdit{TextEditAction::replace_all, "applied!"});
    CHECK(edited.has_value() && *edited);
    const auto after_edit = store.read(*shared_text);
    CHECK(after_edit.has_value() && std::get<std::string>(*after_edit) == "applied!");

    // C++ 호스트 버튼도 동일 InputDispatcher에서 그대로 동작한다.
    CHECK(input.setFocus(cpp_btn_handle).has_value());
    const auto cpp_key = input.dispatchKey({KeyAction::down, {keyCode(LogicalKey::enter)}});
    CHECK(cpp_key.has_value() && cpp_key->handled && cpp_clicks == 1);

    // 포커스·포인터 캡처가 GXML 노드에 걸린 상태에서 언마운트 시 자동 정리 검증
    CHECK(input.setFocus(**gxml_btn_handle).has_value());
    CHECK(input.capturePointer(7, **gxml_btn_handle).has_value());
    CHECK(input.focus().has_value() && *input.focus() == std::optional<ComponentHandle>(**gxml_btn_handle));
    CHECK(input.capturedPointer(7).has_value() && *input.capturedPointer(7) == std::optional<ComponentHandle>(**gxml_btn_handle));

    CHECK(session.unmount().has_value());
    CHECK(!session.isMounted());
    CHECK(input.focus().has_value() && !input.focus()->has_value());
    CHECK(input.capturedPointer(7).has_value() && !input.capturedPointer(7)->has_value());

    // 언마운트 후 호스트 트리는 원래 3노드로 복귀하고 기존 C++ 핸들은 그대로 유효하다.
    const auto post_unmount = tree.snapshot();
    CHECK(post_unmount.has_value() && post_unmount->components.size() == 3);
    CHECK(post_unmount->components[0].handle == host_root);
    CHECK(post_unmount->components[1].handle == cpp_btn_handle);
    CHECK(post_unmount->components[2].handle == gxml_slot);

    // 언마운트된 세션 재사용은 stale_handle로 거부된다.
    CHECK(session.render() == std::unexpected(ErrorCode::stale_handle));
    CHECK(session.find("child-btn") == std::unexpected(ErrorCode::stale_handle));
    CHECK(session.unmount() == std::unexpected(ErrorCode::stale_handle));

    return 0;
}

int testNestedMountsAndParentUnmountInvalidation() {
    auto tree_res = ComponentTree::create();
    CHECK(tree_res.has_value());
    auto& tree = **tree_res;
    const std::array<ComponentSpec, 1> root_spec{{{std::nullopt, 200, 1}}};
    CHECK(tree.commit(root_spec).has_value());
    const auto host_root = tree.snapshot()->components[0].handle;

    auto store_res = StateStore::create(tree);
    auto input_res = InputDispatcher::create(tree);
    CHECK(store_res.has_value() && input_res.has_value());

    // 외부 세션 A를 host_root 아래 마운트
    auto session_a = DocumentSession::mount(
        makePanelDocument("outer", false),
        DocumentMountTarget{&tree, input_res->get(), store_res->get(), host_root, 0});
    CHECK(session_a.has_value());
    const auto outer_slot = (*session_a)->find("outer-slot");
    CHECK(outer_slot.has_value() && outer_slot->has_value());

    // 내부 세션 B를 세션 A의 outer-slot 아래 중첩 마운트
    auto session_b = DocumentSession::mount(
        makePanelDocument("inner", false),
        DocumentMountTarget{&tree, input_res->get(), store_res->get(), **outer_slot, 0});
    CHECK(session_b.has_value());
    CHECK((*session_a)->render().has_value());
    CHECK((*session_b)->render().has_value());
    CHECK(tree.snapshot()->components.size() == 5); // host_root + outer(2) + inner(2)

    // 세션 A 언마운트 시 중첩된 세션 B도 함께 트리에서 정리되고 stale_handle이 된다.
    CHECK((*session_a)->unmount().has_value());
    CHECK(tree.snapshot()->components.size() == 1);
    CHECK(tree.snapshot()->components[0].handle == host_root);
    CHECK(!(*session_b)->isMounted());
    CHECK((*session_b)->render() == std::unexpected(ErrorCode::stale_handle));
    CHECK((*session_b)->find("inner-slot") == std::unexpected(ErrorCode::stale_handle));

    return 0;
}

int testFailedMountRollbackAndNegativeGuards() {
    auto tree_res = ComponentTree::create();
    CHECK(tree_res.has_value());
    auto& tree = **tree_res;
    const std::array<ComponentSpec, 2> host_specs{{
        {std::nullopt, 300, 1},
        {std::size_t{0}, 301, 2},
    }};
    CHECK(tree.commit(host_specs).has_value());
    const auto initial_snap = tree.snapshot();
    CHECK(initial_snap.has_value() && initial_snap->components.size() == 2);
    const auto host_root = initial_snap->components[0].handle;
    const auto host_child = initial_snap->components[1].handle;

    auto store_res = StateStore::create(tree);
    auto input_res = InputDispatcher::create(tree);
    CHECK(store_res.has_value() && input_res.has_value());

    // 1) setup 실패 시 호스트 트리 롤백 검증
    auto failed_setup = DocumentSession::mount(
        makePanelDocument("fail", true),
        DocumentMountTarget{&tree, input_res->get(), store_res->get(), host_child, 0},
        [](StateStore&) -> Result<DocumentHost> {
            return std::unexpected(ErrorCode::evaluation_failed);
        });
    CHECK(!failed_setup.has_value() && failed_setup.error() == ErrorCode::evaluation_failed);
    const auto after_fail_snap = tree.snapshot();
    CHECK(after_fail_snap.has_value() && after_fail_snap->components.size() == 2);
    CHECK(after_fail_snap->components[0].handle == host_root);
    CHECK(after_fail_snap->components[1].handle == host_child);

    // 2) 바인딩 누락 실패 시 호스트 트리 롤백 검증
    auto failed_binding = DocumentSession::mount(
        makePanelDocument("missing-field", true),
        DocumentMountTarget{&tree, input_res->get(), store_res->get(), host_child, 0});
    CHECK(!failed_binding.has_value() && failed_binding.error() == ErrorCode::invalid_argument);
    CHECK(tree.snapshot()->components.size() == 2);
    CHECK(tree.snapshot()->components[1].handle == host_child);

    // 3) 비어있지 않은 호스트 트리에 parent=nullopt 루트 마운트 거부
    auto overwrite_root = DocumentSession::mount(
        makePanelDocument("overwrite", false),
        DocumentMountTarget{&tree, input_res->get(), store_res->get(), std::nullopt, 0});
    CHECK(!overwrite_root.has_value() && overwrite_root.error() == ErrorCode::invalid_argument);

    // 4) null 타깃 거부
    auto null_target = DocumentSession::mount(
        makePanelDocument("null", false),
        DocumentMountTarget{nullptr, input_res->get(), store_res->get(), std::nullopt, 0});
    CHECK(!null_target.has_value() && null_target.error() == ErrorCode::invalid_argument);

    // 5) 이미 언마운트된(stale) parent 핸들 거부
    const std::array<ComponentSpec, 1> shrunk{{{std::nullopt, 300, 1}}};
    CHECK(tree.commit(shrunk).has_value());
    auto stale_parent = DocumentSession::mount(
        makePanelDocument("stale", false),
        DocumentMountTarget{&tree, input_res->get(), store_res->get(), host_child, 0});
    CHECK(!stale_parent.has_value() && stale_parent.error() == ErrorCode::stale_handle);

    // 6) 빈 호스트 트리에 루트 마운트 및 소유 스레드 위반 검증
    CHECK(tree.commit({}).has_value());
    auto root_mounted = DocumentSession::mount(
        makePanelDocument("root-ok", false),
        DocumentMountTarget{&tree, input_res->get(), store_res->get(), std::nullopt, 0});
    CHECK(root_mounted.has_value());
    CHECK((*root_mounted)->isMounted() && !(*root_mounted)->hostParent().has_value());

    ErrorCode wrong_thread_err = ErrorCode::invalid_argument;
    std::thread worker([&]() {
        const auto res = (*root_mounted)->render();
        if (!res) wrong_thread_err = res.error();
    });
    worker.join();
    CHECK(wrong_thread_err == ErrorCode::wrong_thread);

    return 0;
}

} // namespace

int main() {
    if (testMixedHostMountAndIdentityPreservation() != 0) return 1;
    if (testNestedMountsAndParentUnmountInvalidation() != 0) return 1;
    if (testFailedMountRollbackAndNegativeGuards() != 0) return 1;
    std::cout << "core_document_mount_contracts: PASS\n";
    return 0;
}
