#include <graphics-ui/core/designer_engine.hpp>

#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

int fail(const char* expr, int line) {
    std::cerr << "FAIL at line " << line << ": " << expr << "\n";
    return 1;
}

#define CHECK(...) do { if (!(__VA_ARGS__)) return fail(#__VA_ARGS__, __LINE__); } while (false)

int testMinimalPatchRollbackAndUndo() {
    using namespace graphics_ui::core;

    auto eng_res = DesignerEngine::create();
    CHECK(eng_res.has_value());
    auto& eng = **eng_res;

    const std::string init_gxml =
        "<!-- Header Comment -->\n"
        "<Column id=\"root\">\n"
        "  <Button id=\"ok-btn\" text=\"Save\" />\n"
        "  <Label id=\"status\" text=\"\xed\x95\x9c\xea\xb8\x80\" />\n"
        "</Column>\n";
    const std::string init_gcss =
        "/* Theme */\n"
        "#ok-btn {\n"
        "  background: #112233;\n"
        "}\n";

    // 잘못된 GXML(닫는 태그 불일치 / 중복 ID) 로드 거부
    CHECK(eng.loadDocument("<Column id=\"a\"><Button id=\"b\"/></Row>") ==
          std::unexpected(ErrorCode::invalid_argument));
    CHECK(eng.loadDocument("<Column id=\"dup\"><Button id=\"dup\"/></Column>") ==
          std::unexpected(ErrorCode::invalid_argument));
    CHECK(eng.revision() == 0);

    const auto rev1 = eng.loadDocument(init_gxml, init_gcss);
    CHECK(rev1.has_value() && *rev1 == 1);
    CHECK(eng.nodes().size() == 3);
    CHECK(eng.findNode("ok-btn") != nullptr);
    CHECK(eng.findNode("ok-btn")->parent_id == std::optional<std::string>{"root"});

    // 선택 관리
    CHECK(eng.selectNodes({"missing"}) == std::unexpected(ErrorCode::stale_handle));
    CHECK(eng.selectNodes({"ok-btn", "ok-btn", "status"}));
    CHECK(eng.selectedIds().size() == 2);

    // 1. GXML 기존 속성 최소 범위 패치 (주석과 나머지 바이트 100% 보존)
    const auto tx1 = eng.setAttribute(*rev1, "ok-btn", "text", "Apply & Close");
    CHECK(tx1.has_value() && tx1->new_revision == 2);
    CHECK(tx1->applied_patches.size() == 1);
    CHECK(tx1->applied_patches[0].end_byte - tx1->applied_patches[0].start_byte == 4); // "Save"만 교체
    CHECK(eng.gxmlSource().find("<!-- Header Comment -->") != std::string::npos);
    CHECK(eng.gxmlSource().find("text=\"Apply &amp; Close\"") != std::string::npos);

    // 2. GXML 신규 속성 최소 삽입 + stale revision 거부
    CHECK(eng.setAttribute(*rev1, "ok-btn", "disabled", "true") == std::unexpected(ErrorCode::stale_handle));
    const auto tx2 = eng.setAttribute(tx1->new_revision, "ok-btn", "disabled", "true");
    CHECK(tx2.has_value() && tx2->new_revision == 3);
    CHECK(tx2->applied_patches[0].start_byte == tx2->applied_patches[0].end_byte);
    CHECK(eng.gxmlSource().find("disabled=\"true\" />") != std::string::npos);

    // 3. GCSS 기존 속성 값 최소 교체 + 신규 속성 추가 + 신규 선택자 추가
    const auto tx3 = eng.setStyleProperty(tx2->new_revision, "#ok-btn", "background", "#445566");
    CHECK(tx3.has_value() && tx3->new_revision == 4);
    CHECK(eng.gcssSource().find("/* Theme */") != std::string::npos);
    CHECK(eng.gcssSource().find("background: #445566;") != std::string::npos);

    const auto tx4 = eng.setStyleProperty(tx3->new_revision, "#status", "color", "#ffffff");
    CHECK(tx4.has_value() && tx4->new_revision == 5);
    CHECK(eng.gcssSource().find("#status {\n  color: #ffffff;\n}") != std::string::npos);

    // 4. 무효 패치(태그 깨짐) 및 외부 validator 실패 시 원자적 롤백
    const std::string before_fail_gxml = eng.gxmlSource();
    const std::string before_fail_gcss = eng.gcssSource();
    CHECK(eng.applyPatches(tx4->new_revision, {DesignerTextPatch{DesignerSourceKind::gxml, 0, 10, "<Broken"}}) ==
          std::unexpected(ErrorCode::invalid_argument));
    CHECK(eng.setAttribute(
              tx4->new_revision,
              "ok-btn",
              "text",
              "Rejected",
              [](std::string_view, std::string_view) { return false; }) ==
          std::unexpected(ErrorCode::evaluation_failed));
    CHECK(eng.revision() == tx4->new_revision);
    CHECK(eng.gxmlSource() == before_fail_gxml);
    CHECK(eng.gcssSource() == before_fail_gcss);

    // 5. UTF-8 멀티바이트 경계 중간 패치 거부
    const std::size_t kr_pos = eng.gxmlSource().find("\xed\x95\x9c");
    CHECK(kr_pos != std::string::npos);
    CHECK(eng.applyPatches(tx4->new_revision, {DesignerTextPatch{DesignerSourceKind::gxml, kr_pos + 1, kr_pos + 2, "x"}}) ==
          std::unexpected(ErrorCode::invalid_argument));

    // 6. Undo / Redo 라운드트립
    CHECK(eng.canUndo() && !eng.canRedo());
    const auto u1 = eng.undo(tx4->new_revision);
    CHECK(u1.has_value() && eng.gcssSource().find("#status") == std::string::npos);
    CHECK(eng.canRedo());
    const auto r1 = eng.redo(*u1);
    CHECK(r1.has_value() && eng.gcssSource().find("#status") != std::string::npos);
    CHECK(eng.undo(*u1) == std::unexpected(ErrorCode::stale_handle));

    // 타 스레드 호출 거부
    ErrorCode thread_err = ErrorCode::invalid_argument;
    std::thread worker([&]() {
        const auto res = eng.undo(*r1);
        if (!res) thread_err = res.error();
    });
    worker.join();
    CHECK(thread_err == ErrorCode::wrong_thread);
    return 0;
}

} // namespace

int main() {
    if (testMinimalPatchRollbackAndUndo() != 0) return 1;
    std::cout << "core_designer_engine_contracts PASS\n";
    return 0;
}
