#include <graphics-ui/core/document.hpp>
#include <graphics-ui/core/document_ir.hpp>
#include <graphics-ui/core/render.hpp>

#include <cstdlib>
#include <fstream>
#include <iostream>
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

Document buildDirectCppExtendedDocument() {
    Document doc;
    auto add = [&](std::string id, std::optional<std::size_t> parent, DocumentKind type,
                   bool horizontal = false, std::string text = {}, std::string text_field = {},
                   std::string enabled_field = {}, std::string command = {}) -> std::size_t {
        DocumentNode n;
        n.id = std::move(id);
        n.parent = parent;
        n.type = type;
        n.horizontal = horizontal;
        n.text = std::move(text);
        n.text_field = std::move(text_field);
        n.enabled_field = std::move(enabled_field);
        n.command = std::move(command);
        doc.nodes.push_back(std::move(n));
        return doc.nodes.size() - 1;
    };

    const auto root = add("root", std::nullopt, DocumentKind::window);
    doc.nodes[root].style.width = 1280;
    doc.nodes[root].style.height = 720;

    const auto menubar = add("menubar", root, DocumentKind::menu_bar, true);
    add("file-save", menubar, DocumentKind::menu_item, false, "Save", "", "can_save", "save_doc");

    const auto toolbar = add("toolbar", root, DocumentKind::toolbar, true);
    add("run-btn", toolbar, DocumentKind::button, false, "Run", "", "", "run_app");

    const auto ribbon = add("ribbon", root, DocumentKind::ribbon, true);
    add("ribbon-group", ribbon, DocumentKind::panel);

    const auto splitter = add("main-split", root, DocumentKind::splitter, true);
    doc.nodes[splitter].style.width = 800;
    doc.nodes[splitter].style.height = 200;
    const auto tabs = add("tabs", splitter, DocumentKind::tab_control);
    doc.nodes[tabs].style.width = 400;
    doc.nodes[tabs].style.height = 160;
    const auto tab_main = add("tab-main", tabs, DocumentKind::tab_item, false, "main.cpp");
    doc.nodes[tab_main].style.width = 400;
    doc.nodes[tab_main].style.height = 140;
    const auto editor = add("editor", tab_main, DocumentKind::code_editor, false, "", "source_text", "", "edit_source");
    doc.nodes[editor].style.width = 400;
    doc.nodes[editor].style.height = 120;

    const auto inspector = add("inspector", splitter, DocumentKind::property_grid);
    add("prop-label", inspector, DocumentKind::text_block, false, "Properties");

    const auto graph = add("graph", root, DocumentKind::node_graph);
    add("canvas", graph, DocumentKind::virtual_canvas);

    const auto dialog = add("confirm-dialog", root, DocumentKind::dialog, false, "Confirm");
    add("confirm-msg", dialog, DocumentKind::text_block, false, "Proceed?");

    const auto status = add("statusbar", root, DocumentKind::status_bar, true);
    add("status-text", status, DocumentKind::text_block, false, "Ready");

    return doc;
}

void testDirectExtendedDocumentSession() {
    Document doc = buildDirectCppExtendedDocument();
    int save_clicks = 0;
    int run_clicks = 0;
    std::string edited_source;

    auto session = DocumentSession::create(std::move(doc), [&](StateStore& store) -> Result<DocumentHost> {
        auto can_save = store.define(true);
        auto is_dirty = store.define(false);
        auto source_text = store.define(std::string("int main() {}"));
        if (!can_save || !is_dirty || !source_text) {
            return std::unexpected(ErrorCode::invalid_argument);
        }
        DocumentHost host;
        host.fields.push_back({"can_save", *can_save});
        host.fields.push_back({"is_dirty", *is_dirty});
        host.fields.push_back({"source_text", *source_text});
        host.commands.push_back({"save_doc", DocumentCommand::Invoke{[&]() -> Result<void> {
            ++save_clicks;
            return {};
        }}, ""});
        host.commands.push_back({"run_app", DocumentCommand::Invoke{[&]() -> Result<void> {
            ++run_clicks;
            return {};
        }}, ""});
        host.commands.push_back({"edit_source", DocumentCommand::Edit{[&](std::string_view v) -> Result<void> {
            edited_source.assign(v);
            return {};
        }}, "source_text"});
        return host;
    });
    CHECK(session.has_value());
    CHECK((*session)->render().has_value());

    MockRenderer mock;
    CHECK(mock.replay((*session)->display()).has_value());
    CHECK(!mock.recording()->draws().empty());

    // CodeEditor 노드를 primary 클릭해 포커스를 준 뒤 텍스트 편집 계약 확인
    auto ed_handle = (*session)->find("editor");
    CHECK(ed_handle.has_value() && ed_handle->has_value());
    const auto& boxes = (*session)->layout().boxes();
    bool clicked = false;
    for (const auto& box : boxes) {
        if (box.component == **ed_handle) {
            const LayoutPoint center{box.bounds.x + box.bounds.width * 0.5, box.bounds.y + box.bounds.height * 0.5};
            auto pdown = (*session)->pointer({PointerAction::down, 1, center.x, center.y, PointerButton::primary});
            auto pup = (*session)->pointer({PointerAction::up, 1, center.x, center.y, PointerButton::primary});
            CHECK(pdown.has_value() && pup.has_value() && pdown->target == **ed_handle);
            clicked = true;
            break;
        }
    }
    CHECK(clicked);
    auto edited = (*session)->editText("editor", TextEdit{TextEditAction::replace_all, "int main() { return 0; }"});
    CHECK(edited.has_value() && *edited);
    CHECK(edited_source == "int main() { return 0; }");
}

void testCompiledIrParity(const char* ir_path) {
    std::ifstream in(ir_path, std::ios::binary | std::ios::ate);
    CHECK(in.good());
    const auto size = in.tellg();
    CHECK(size > 0);
    std::string bytes(static_cast<std::size_t>(size), '\0');
    in.seekg(0);
    CHECK(static_cast<bool>(in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))));

    auto loaded = loadDocumentIr(std::as_bytes(std::span(bytes)));
    CHECK(loaded.has_value());
    if (!loaded) {
        return;
    }

    const Document direct = buildDirectCppExtendedDocument();
    CHECK(loaded->document.nodes.size() == direct.nodes.size());
    for (std::size_t i = 0; i < std::min(loaded->document.nodes.size(), direct.nodes.size()); ++i) {
        CHECK(loaded->document.nodes[i].id == direct.nodes[i].id);
        CHECK(loaded->document.nodes[i].parent == direct.nodes[i].parent);
        CHECK(loaded->document.nodes[i].type == direct.nodes[i].type);
        CHECK(loaded->document.nodes[i].horizontal == direct.nodes[i].horizontal);
    }

    auto make_host = [](StateStore& store) -> Result<DocumentHost> {
        auto can_save = store.define(true);
        auto is_dirty = store.define(false);
        auto source_text = store.define(std::string("int main() {}"));
        if (!can_save || !is_dirty || !source_text) {
            return std::unexpected(ErrorCode::invalid_argument);
        }
        DocumentHost host;
        host.fields.push_back({"can_save", *can_save});
        host.fields.push_back({"is_dirty", *is_dirty});
        host.fields.push_back({"source_text", *source_text});
        host.commands.push_back({"save_doc", DocumentCommand::Invoke{[]() -> Result<void> { return {}; }}, ""});
        host.commands.push_back({"run_app", DocumentCommand::Invoke{[]() -> Result<void> { return {}; }}, ""});
        host.commands.push_back({"edit_source", DocumentCommand::Edit{[](std::string_view) -> Result<void> { return {}; }}, "source_text"});
        return host;
    };

    auto ir_session = DocumentSession::create(std::move(loaded->document), make_host);
    CHECK(ir_session.has_value());
    CHECK((*ir_session)->render().has_value());

    MockRenderer ir_mock;
    CHECK(ir_mock.replay((*ir_session)->display()).has_value());
    CHECK(!ir_mock.recording()->draws().empty());
}

} // namespace

int main(int argc, char** argv) {
    testDirectExtendedDocumentSession();
    if (argc >= 2) {
        testCompiledIrParity(argv[1]);
    }
    if (g_failures > 0) {
        std::cerr << g_failures << " document schema contract checks failed\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
