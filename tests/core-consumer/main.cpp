#include <graphics-ui/core/application_host.hpp>
#include <graphics-ui/core/build_pipeline.hpp>
#include <graphics-ui/core/code_editor.hpp>
#include <graphics-ui/core/command_bars.hpp>
#include <graphics-ui/core/controls.hpp>
#include <graphics-ui/core/debugger_dap.hpp>
#include <graphics-ui/core/designer_engine.hpp>
#include <graphics-ui/core/dialog_tooltip.hpp>
#include <graphics-ui/core/document.hpp>
#include <graphics-ui/core/document_ir.hpp>
#include <graphics-ui/core/drag_drop.hpp>
#include <graphics-ui/core/game_runtime.hpp>
#include <graphics-ui/core/ide_workspace.hpp>
#include <graphics-ui/core/language_service.hpp>
#include <graphics-ui/core/multi_selection.hpp>
#include <graphics-ui/core/node_graph.hpp>
#include <graphics-ui/core/overlay.hpp>
#include <graphics-ui/core/package_catalog.hpp>
#include <graphics-ui/core/profiler.hpp>
#include <graphics-ui/core/property_grid.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/resources.hpp>
#include <graphics-ui/core/semantic_tree.hpp>
#include <graphics-ui/core/splitter_tabs.hpp>
#include <graphics-ui/core/state_store.hpp>
#include <graphics-ui/core/style.hpp>
#include <graphics-ui/core/syntax.hpp>
#include <graphics-ui/core/terminal_git.hpp>
#include <graphics-ui/core/text.hpp>
#include <graphics-ui/core/text_document.hpp>
#include <graphics-ui/core/virtual_canvas.hpp>
#include <graphics-ui/core/workspace_index.hpp>

#include <array>
#include <fstream>

using namespace graphics_ui::core;
static_assert(version.major == 0 && version.minor == 4 && version.patch == 0);

int main(int argc, char** argv) {
    if (loadDocumentIr({}) != std::unexpected(ErrorCode::invalid_argument)) return 1;
    {
        auto application = ApplicationHost::create();
        if (!application) return 1;
        const std::array feedback{TextFeedbackSpan{0, 3, TextFeedbackStyle::underline | TextFeedbackStyle::primary}};
        bool saw_feedback = false;
        HostWindowCallbacks callbacks;
        callbacks.text = [&](const HostTextEvent& event) -> Result<void> {
            if (event.action == HostTextAction::update)
                saw_feedback = event.utf8 == "\xed\x95\x9c" && event.feedback.size() == 1 && event.feedback.front() == feedback.front();
            return {};
        };
        const auto window = (*application)->openWindow({300, 200, 1.5, false}, std::move(callbacks));
        if (!window) return 1;
        const auto context = (*application)->context(*window);
        if (!context || context->tree.commit(std::array<ComponentSpec, 1>{{{std::nullopt, 1, 1}}}) != 1) return 1;
        const auto root = context->tree.snapshot();
        if (!root) return 1;
        const auto root_handle = root->components.front().handle;
        if (!context->input.setFocusable(root_handle, true) || !(*application)->setFocused(*window, true)) return 1;
        const auto traversed = (*application)->key(*window, {KeyAction::down, {keyCode(LogicalKey::tab)}});
        if (!traversed || !traversed->handled) return 1;
        const auto composition = (*application)->beginComposition(*window);
        if (!composition || !(*application)->updateComposition(*window, *composition, "\xed\x95\x9c", {3, 3}, feedback) ||
            !saw_feedback || !(*application)->cancelComposition(*window, *composition) ||
            projectTextFeedback("A\xed\x95\x9c", 1, 3, feedback) !=
                std::vector{TextFeedbackSpan{1, 4, feedback.front().style}} ||
            (*application)->toLogical(*window, {150, 90}) != LayoutPoint{100, 60} ||
            !(*application)->closeWindow(*window) || (*application)->state(*window) != std::unexpected(ErrorCode::stale_handle)) return 1;
    }

    Document document;
    if (argc == 2) {
        std::ifstream input(argv[1], std::ios::binary | std::ios::ate);
        const auto size = input.tellg();
        if (size <= 0 || static_cast<std::uint64_t>(size) > document_ir_byte_limit) return 1;
        std::string bytes(static_cast<std::size_t>(size), '\0');
        input.seekg(0);
        if (!input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) return 1;
        auto loaded = loadDocumentIr(std::as_bytes(std::span(bytes)));
        if (!loaded || loaded->sources.size() != 1 || loaded->document.nodes.front().id != "root") return 1;
        document = std::move(loaded->document);
    } else {
        auto& window = document.nodes.emplace_back();
        window.id = "root";
        window.type = DocumentKind::window;
        auto& label_node = document.nodes.emplace_back();
        label_node.id = "content";
        label_node.parent = 0;
        label_node.type = DocumentKind::text_block;
        label_node.text = "Installed document";
    }
    auto session = DocumentSession::create(std::move(document));
    MockRenderer document_paint;
    if (!session || !(*session)->render() || !document_paint.replay((*session)->display()) ||
        document_paint.recording()->draws().size() != 1 ||
        std::get<DrawText>(document_paint.recording()->draws()[0].command).utf8 != "Installed document") return 1;

    const auto text_offsets = textBoundaries("e\xcc\x81");
    if (!text_offsets || text_offsets->scalars != std::vector<std::size_t>{0, 1, 3} ||
        text_offsets->graphemes != std::vector<std::size_t>{0, 3}) return 1;

    {
        auto res_dict = ResourceDictionary::create();
        auto tmpl_reg = TemplateRegistry::create();
        if (!res_dict || !tmpl_reg) return 1;
        const auto root_scope = (*res_dict)->rootScope();
        if (!(*res_dict)->setKeyTypeConstraint("accent", ResourceKind::color) ||
            !(*res_dict)->setResource(root_scope, "accent", RenderColor{20, 120, 220, 255}) ||
            !(*res_dict)->registerTheme({"dark", {{"accent", RenderColor{80, 180, 255, 255}}}}) ||
            !(*res_dict)->applyTheme("dark") ||
            (*res_dict)->resolveColor(root_scope, "accent") != RenderColor{80, 180, 255, 255} ||
            !(*res_dict)->rollbackTheme() ||
            (*res_dict)->resolveColor(root_scope, "accent") != RenderColor{20, 120, 220, 255}) return 1;
        if (!(*tmpl_reg)->registerTemplate((*tmpl_reg)->rootScope(), ControlTemplate{"Card", "Panel", "StackPanel", {}, {}}) ||
            !(*tmpl_reg)->resolveTemplate((*tmpl_reg)->rootScope(), "Card")) return 1;

        auto host_tree = ComponentTree::create();
        if (!host_tree || !(*host_tree)->commit(std::array<ComponentSpec, 1>{{{std::nullopt, 50, 1}}})) return 1;
        const auto host_parent = (*host_tree)->snapshot()->components.front().handle;
        auto host_store = StateStore::create(**host_tree);
        auto host_input = InputDispatcher::create(**host_tree);
        if (!host_store || !host_input) return 1;
        Document mounted_doc;
        auto& mroot = mounted_doc.nodes.emplace_back();
        mroot.id = "m-root";
        mroot.type = DocumentKind::window;
        auto& mlabel = mounted_doc.nodes.emplace_back();
        mlabel.id = "m-label";
        mlabel.parent = 0;
        mlabel.type = DocumentKind::text_block;
        mlabel.text = "Mounted";
        auto mounted_sess = DocumentSession::mount(
            std::move(mounted_doc), DocumentMountTarget{host_tree->get(), host_input->get(), host_store->get(), host_parent, 0});
        if (!mounted_sess || !(*mounted_sess)->isMounted() || !(*mounted_sess)->render({{320.0, 320.0}, {}}) ||
            (*mounted_sess)->activeBreakpointWidth() != 320.0 || !(*mounted_sess)->resolvedBounds("m-label") ||
            (*mounted_sess)->reloadVersion() != 1 || !(*mounted_sess)->focus() || !(*mounted_sess)->scrollOffset("m-root") ||
            !(*mounted_sess)->unmount() || (*host_tree)->snapshot()->components.size() != 1) return 1;

        auto ide = IdeWorkspaceShell::create();
        if (!ide || !(*ide)->openProject({"ConsumerIDE", "/ide", {}})->allowed) return 1;
        const auto doc_tab = (*ide)->openDocument("main.cpp", "int main() {}");
        if (!doc_tab || !(*ide)->requestExit(false)->allowed) return 1;

        auto ws_idx = WorkspaceIndex::create();
        if (!ws_idx || !(*ws_idx)->upsertFile("src/a.cpp", "class Foo {};")) return 1;
        const auto defs = (*ws_idx)->findDefinitions("Foo");
        if (!defs || defs->symbols.size() != 1) return 1;

        auto bp = BuildPipelineModel::create();
        BuildPreset preset;
        preset.name = "rel";
        preset.display_name = "Release";
        preset.generator = "Ninja";
        preset.binary_dir = "out/rel";
        preset.build_type = "Release";
        preset.enable_aot = true;
        if (!bp || !(*bp)->loadPresets({std::move(preset)}) || (*bp)->state() != BuildRunState::idle) return 1;

        auto term = TerminalSessionModel::create();
        const auto sid = term ? (*term)->startSession("sh", "echo ok") : std::unexpected(ErrorCode::out_of_memory);
        if (!sid || !(*term)->appendOutput(*sid, TerminalStream::stdout_stream, "ok\n") || !(*term)->finishSession(*sid, 0)) return 1;

        auto git = GitWorkspaceModel::create();
        const auto grev = git ? (*git)->loadStatusPorcelain("main", " M a.cpp\n") : std::unexpected(ErrorCode::out_of_memory);
        if (!grev || (*git)->mutationCount() != 0 || (*git)->unstagedEntries().size() != 1) return 1;

        auto dbg = DebugSessionModel::create();
        const auto dsid = dbg ? (*dbg)->beginLaunch("lldb-dap", "app.exe") : std::unexpected(ErrorCode::out_of_memory);
        if (!dsid || !(*dbg)->completeInitialize(*dsid) || !(*dbg)->requestTerminate(*dsid) || !(*dbg)->finishSession(*dsid, 0)) return 1;

        auto prof = ProfilerSessionModel::create();
        const auto cap = prof ? (*prof)->startCapture(ProfilerProvenance{"Headless", "CPU", "smoke", false, false}) : std::unexpected(ErrorCode::out_of_memory);
        if (!cap || !(*prof)->recordFrame(*cap, ProfilerFrameSample{1, 10.0, 20.0, 5.0, 2.0, std::nullopt, std::nullopt, 512, std::nullopt, std::nullopt})) return 1;
        const auto prep = (*prof)->stopCapture(*cap);
        if (!prep || prep->gpu_pass_us.has_value() || prep->frame_count != 1) return 1;

        auto pkg = PackageCatalogModel::create();
        PackageManifest m{"tpl.smoke", "Smoke", {0, 1, 0}, PackageKind::project_template, {0, 0, 1}, std::nullopt, false, {}, {{"main.cpp", "// {{PROJECT_NAME}}"}}};
        if (!pkg || !(*pkg)->discoverPackage(std::move(m), PackageTrustState::trusted_offline)) return 1;
        const auto gen = (*pkg)->instantiateOfflineTemplate("tpl.smoke", "Demo");
        if (!gen || gen->size() != 1 || (*gen)[0].content != "// Demo") return 1;

        auto dsg = DesignerEngine::create();
        const auto drev = dsg ? (*dsg)->loadDocument("<Column id=\"r\"><Button id=\"b\" text=\"A\"/></Column>", "#b { color: #111; }") : std::unexpected(ErrorCode::out_of_memory);
        const auto dtx = drev ? (*dsg)->setAttribute(*drev, "b", "text", "B") : std::unexpected(ErrorCode::invalid_argument);
        if (!dtx || (*dsg)->gxmlSource().find("text=\"B\"") == std::string::npos) return 1;

        auto gr = GameRuntimeHost::create();
        HudDocumentSpec hdoc;
        hdoc.widgets.push_back(HudWidgetSpec{"hp", "ProgressBar", "HP", std::nullopt, 0, HudAnchor::top_left, 8, 8, 120, 24});
        const std::array<WorldUiAnchorSpec, 1> wa{{{"npc", "NPC", 0.0, 0.0, 0.25}}};
        if (!gr || !(*gr)->mountDocument(std::move(hdoc)) || !(*gr)->resolveLayout(HudViewportSpec{}) ||
            !(*gr)->projectWorldUi(wa, WorldCameraMatrix{})) return 1;
    }

    {
        auto text_doc = TextDocument::create("hello\r\n\xed\x95\x9c");
        if (!text_doc || (*text_doc)->revision() != 0 || (*text_doc)->lineCount() != 2) return 1;
        const auto snap0 = (*text_doc)->snapshot();
        if (!snap0 || !snap0->valid() || snap0->revision() != 0) return 1;
        const auto edited = (*text_doc)->applyEdit(0, TextDocumentEdit{5, 5, "!"});
        if (!edited || edited->revision != 1 || (*text_doc)->lineText(0) != std::string("hello!")) return 1;
        if ((*text_doc)->applyEdit(0, TextDocumentEdit{0, 0, "x"}) != std::unexpected(ErrorCode::stale_handle)) return 1;
        if (snap0->fullText() != std::string("hello\r\n\xed\x95\x9c")) return 1;
        if (!(*text_doc)->undo(1) || (*text_doc)->fullText() != std::string("hello\r\n\xed\x95\x9c")) return 1;

        auto syntax = SyntaxHighlighter::create(SyntaxLanguage::cpp);
        if (!syntax || !(*syntax)->sync(**text_doc)) return 1;
        const auto spans = (*syntax)->lineSpans((*text_doc)->revision(), 0);
        if (!spans || !validateSyntaxLineSpans(**text_doc, *spans)) return 1;
        if ((*syntax)->lineSpans((*text_doc)->revision() + 1, 0) != std::unexpected(ErrorCode::stale_handle)) return 1;

        auto lsp = LspClientSession::create();
        if (!lsp || !(*lsp)->initialize("file:///workspace")) return 1;
        if (utf8ByteToLspPosition(**text_doc, 7) != LspPosition{1, 0}) return 1;

        auto overlay = OverlayManager::create();
        const std::array<MenuItem, 1> menu_items{{MenuItem{7, "Run", MenuItemKind::action, true, false, std::nullopt, {}}}};
        if (!overlay || !(*overlay)->openContextMenu({10, 10}, {200, 200}, menu_items) || (*overlay)->depth() != 1) return 1;
        const auto act = (*overlay)->handleKey(KeyAction::down, KeyChord{keyCode(LogicalKey::enter), KeyModifiers::none}, {200, 200});
        if (!act || act->activated_command_id != std::uint32_t{7} || (*overlay)->hasOpenOverlays()) return 1;

        auto multi_sel = MultiSelectionModel::create();
        const std::array<ListItemKey, 3> keys{1, 2, 3};
        if (!multi_sel || !(*multi_sel)->syncProjection(keys, keys) || !(*multi_sel)->selectSingle(1) ||
            !(*multi_sel)->selectRangeTo(3) || (*multi_sel)->selectedCount() != 3) return 1;

        auto dnd_tree = ComponentTree::create();
        const std::array<ComponentSpec, 2> dnd_specs{{{std::nullopt, 1, 1, true}, {0, 2, 2, true}}};
        if (!dnd_tree || (*dnd_tree)->commit(dnd_specs) != 1) return 1;
        const auto dnd_snap = (*dnd_tree)->snapshot();
        auto dnd = DragDropManager::create(**dnd_tree);
        if (!dnd || !(*dnd)->registerTarget({dnd_snap->components[1].handle, {0, 0, 50, 50}, {"text/plain"}, DragOperation::move, 0, {}})) return 1;
        const auto dnd_id = (*dnd)->beginKeyboardDrag(dnd_snap->components[0].handle, DragPayload{"text/plain", {}}, DragOperation::move, "x");
        if (!dnd_id || (*dnd)->drop(*dnd_id)->outcome != DragSessionOutcome::committed) return 1;

        const std::array<PropertySchema, 1> pg_schema{{{"title", "Title", "General", PropertyValueKind::text, false, std::nullopt, std::nullopt, 64, {}}}};
        auto pg = PropertyGridModel::create(pg_schema);
        if (!pg || !(*pg)->upsertTarget({1, {{"title", std::string("A")}}}) ||
            !(*pg)->setSelectedTargets(std::array<PropertyTargetId, 1>{1}) ||
            (*pg)->applyWrite(0, {"title", std::string("B")}) != 1 ||
            (*pg)->undo(1) != 2 || (*pg)->readTargetProperty(1, "title") != PropertyValue{std::string("A")}) return 1;

        const std::array<SplitterPaneSpec, 2> panes{{{1, 1.0, 40.0, std::nullopt, true, false}, {2, 1.0, 40.0, std::nullopt, false, false}}};
        auto splitter = SplitterModel::create(SplitterOrientation::horizontal, panes, 6.0);
        if (!splitter || !(*splitter)->arrange({0, 0, 206, 100}) || !(*splitter)->setCollapsed(1, true)) return 1;
        auto tab_ctrl = TabControlModel::create();
        if (!tab_ctrl || !(*tab_ctrl)->addTab({1, "main.cpp", true, false, false}, true) ||
            (*tab_ctrl)->activeTab() != std::optional<TabId>{1}) return 1;

        auto graph = NodeGraphModel::create(256.0);
        if (!graph ||
            !(*graph)->addNode({1, "A", {0, 0, 100, 50}, {{1, GraphPortDirection::output, "f", {100, 25}, 0}}}) ||
            !(*graph)->addNode({2, "B", {160, 0, 100, 50}, {{1, GraphPortDirection::input, "f", {0, 25}, 0}}}) ||
            !(*graph)->addEdge({1, 1, 1, 2, 1}) || (*graph)->edgeCount() != 1) return 1;

        auto vc = VirtualCanvasModel::create(256.0);
        if (!vc || !(*vc)->setRowCount(1000, 20.0) || !(*vc)->realizeRows({0, 0, 200, 100}, 2) ||
            !(*vc)->upsertItem({1, {0, 0, 50, 50}, 0, {10, 20, 30, 255}, true}) ||
            !(*vc)->buildClippedCommands({0, 0, 200, 100}, 0.0)) return 1;

        auto ed = CodeEditorModel::create("line1\nline2\nline3");
        if (!ed || !(*ed)->moveCaret(CodeEditorMove::line_end) || !(*ed)->insertText("!") ||
            !(*ed)->foldRange(1, 2) || (*ed)->visibleLineCount() != 2 ||
            (*ed)->replaceAll("line", "L") != std::size_t{3} ||
            !(*ed)->layoutViewport({0, 0, 400, 100}) || (*ed)->document().lineText(0) != std::string("L1!")) return 1;

        auto cmd_reg = CommandRegistry::create();
        const std::array<ToolbarItemSpec, 1> tb_items{{{1, 64.0, false}}};
        auto tb = ToolbarModel::create(tb_items);
        const std::array<StatusSegmentSpec, 1> sb_segs{{{1, "OK", StatusAlignment::left, 40.0, 80.0, 1}}};
        auto sb = StatusBarModel::create(sb_segs);
        const std::array<RibbonTabSpec, 1> rb_tabs{{{1, "Home", {{1, "File", {1}, 64.0, 64.0}}}}};
        auto rb = RibbonModel::create(rb_tabs);
        if (!cmd_reg || !(*cmd_reg)->registerCommand({1, "Save", std::nullopt, true, false, false}) ||
            !tb || !(*tb)->arrange({0, 0, 200, 32}, **cmd_reg) ||
            !sb || !(*sb)->arrange({0, 0, 200, 24}) ||
            !rb || !(*rb)->arrange({0, 0, 200, 80}, **cmd_reg)) return 1;

        auto dlg = DialogManager::create();
        auto tip = TooltipController::create();
        if (!dlg || !(*dlg)->openDialog({"Confirm", DialogModality::modal, {240, 120}}) || !(*dlg)->hasActiveModal() ||
            !tip || !(*tip)->hoverEnter({1, "Hint", {10, 10, 40, 20}, {80, 24}, 0, 0}, 0) ||
            (*tip)->state() != TooltipState::visible || (*tip)->isInteractive()) return 1;

        auto sem = SemanticTree::create();
        if (!sem || !(*sem)->upsertNode({1, std::nullopt, std::nullopt, SemanticRole::window, "App"}) ||
            !(*sem)->upsertNode({2, 1, std::nullopt, SemanticRole::button, "Run", "", "", {0, 0, 60, 24}, SemanticState::enabled, SemanticAction::focus | SemanticAction::invoke}) ||
            (*sem)->navigateFocus(true) != std::optional<SemanticNodeId>{2}) return 1;

        Document ext_doc;
        ext_doc.nodes.push_back({"root", std::nullopt, DocumentKind::window, {}, {}, false, 1, {}, "", "", "", "", true});
        ext_doc.nodes.push_back({"tb", 0, DocumentKind::toolbar, {}, {}, true, 1, {}, "", "", "", "", true});
        ext_doc.nodes.push_back({"ed", 0, DocumentKind::code_editor, {}, {}, false, 1, {}, "code", "", "", "", true});
        auto ext_session = DocumentSession::create(std::move(ext_doc));
        if (!ext_session || !(*ext_session)->render()) return 1;
    }

    auto buffer = ByteBuffer::create(8);
    if (!buffer || buffer->bytes().size() != 8 || buffer->bytes().front() != std::byte{0}) return 1;
    buffer->bytes().back() = std::byte{42};
    const auto& read_only = *buffer;
    if (read_only.bytes().back() != std::byte{42}) return 1;

    bool released{};
    auto tree = ComponentTree::create();
    const std::array<ComponentSpec, 2> components{{{std::nullopt, 1, 0}, {0, 2, 1}}};
    if (!tree || (*tree)->commit(components) != 1) return 1;
    const auto mounted = (*tree)->snapshot();
    if (!mounted || mounted->components.size() != 2) return 1;
    const auto child = mounted->components[1].handle;
    if (!(*tree)->onUnmount(child, [&, child](ComponentHandle handle) noexcept { released = handle == child; })) return 1;
    auto store = StateStore::create(**tree);
    if (!store) return 1;
    const auto source = (*store)->define(std::int64_t{1});
    if (!source) return 1;
    const auto computed = (*store)->defineComputed(StateType::integer, [&](const StateReader& read) -> Result<StateValue> {
        auto value = read.read(*source);
        if (!value) return value;
        return std::get<std::int64_t>(*value) + 1;
    });
    if (!computed) return 1;
    bool noticed{};
    const auto observer = (*store)->subscribe(*computed, child, [&](const StateChange& change) noexcept {
        noticed = change.revision == 1 && change.value == StateValue{std::int64_t{5}};
    });
    const auto sender = (*store)->sender();
    if (!observer || !sender || !sender->post(child, std::array{StateWrite{*source, std::int64_t{4}}})) return 1;
    const auto results = (*store)->drain();
    if (!results || results->size() != 1 || results->front() != 1 || !noticed) return 1;
    auto input = InputDispatcher::create(**tree);
    if (!input || !(*input)->setFocusable(child, true) || !(*input)->setFocus(child)) return 1;
    const KeyChord shortcut{83, KeyModifiers::control};
    if (!(*input)->setShortcut(child, shortcut, [&](const KeyEvent&) noexcept {
        return (*store)->transact(std::array{StateWrite{*source, std::int64_t{6}}}) == 2;
    })) return 1;
    const auto dispatched = (*input)->dispatchKey({KeyAction::down, shortcut});
    if (!dispatched || !dispatched->handled || (*store)->read(*computed) != StateValue{std::int64_t{7}}) return 1;
    LayoutStyle grid;
    grid.kind = LayoutKind::grid;
    grid.padding = {2, 1, 3, 2};
    unsigned intrinsic_calls{};
    const std::array layout{LayoutNode{mounted->components[0].handle, grid, {}},
        LayoutNode{child, {}, [&](const LayoutConstraints&) -> Result<LayoutSize> {
            ++intrinsic_calls;
            return LayoutSize{24, 10};
        }, 0}};
    LayoutCache layout_cache;
    if (!layout_cache.measure(*mounted, layout)) return 1;
    const auto measured = layout_cache.measure(*mounted, layout);
    if (!measured || measured->size() != LayoutSize{29, 13} || intrinsic_calls != 1) return 1;
    const auto frame = arrangeLayout(*measured, {-2, 4});
    if (!frame || frame->boxes().size() != 2 || frame->boxes()[1].bounds != LayoutRect{0, 5, 24, 10}) return 1;
    auto flex = layout;
    flex[0].style.kind = LayoutKind::flex_row;
    flex[1].style.flex_basis = 24;
    flex[1].style.flex_grow = 1;
    const auto expanded = layout_cache.measure(*mounted, flex, {{40, 40}, {}});
    if (!expanded || expanded->size() != LayoutSize{40, 13} || intrinsic_calls != 2) return 1;
    const auto flex_frame = arrangeLayout(*expanded, {-2, 4});
    if (!flex_frame || flex_frame->boxes()[1].bounds != LayoutRect{0, 5, 35, 10}) return 1;
    const auto root = mounted->components.front().handle;
    StylePatch panel;
    panel.fill = StyleTokenRef<RenderColor>{"panel.fill"};
    const ThemeDefinition theme{{{"panel.fill", RenderColor{16, 24, 32}}},
        {{StyleLayer::role, "panel", {}, panel}}};
    StyleEngine styles;
    const std::array targets{StyleNode{root, "panel", {}, {}, {}, {}}};
    if (!styles.reload(theme, *mounted, targets, 40)) return 1;
    const auto* panel_style = styles.frame().find(root);
    if (!panel_style || panel_style->properties.fill != RenderColor{16, 24, 32}) return 1;
    const std::array<DrawCommand, 1> background{FillRect{{0, 0, 29, 13}, panel_style->properties.fill}};
    const auto label = makeText({0, 0, 28, 10}, "Settings", panel_style->properties);
    if (!label) return 1;
    const std::array<DrawCommand, 1> text{*label};
    const std::array paints{RenderNode{child, true, text}, RenderNode{mounted->components[0].handle, false, background}};
    const auto display = buildDisplayList(*frame, paints);
    MockRenderer mock;
    if (!display || !mock.replay(*display) || mock.recording()->treeRevision() != 1 || mock.recording()->draws().size() != 2 ||
        mock.recording()->draws()[1].visible_bounds != LayoutRect{0, 5, 24, 10}) return 1;
    // The installed Core understands logical image commands without an SDK target.
    const DrawImage image{{0, 0, 2, 2}, {4, 1, 7}, {0, 0, 1, 1}, {255, 255, 255, 192}};
    if (!mock.replay(std::array<RenderCommand, 1>{image}, 2) ||
        mock.recording()->draws().size() != 1 || std::get<DrawImage>(mock.recording()->draws()[0].command) != image) return 1;
    Button button(**input, child);
    if (!button.setEnabled(true)) return 1;
    unsigned activations{};
    if (!(*input)->setHandler(child, [&](const RoutedEvent& event) noexcept -> EventReply {
        const auto action = button.handle(event);
        if (!action) return {};
        activations += action->activated;
        return action->reply;
    })) return 1;
    const auto keyboard = (*input)->dispatchKey({KeyAction::down, {enter_key}});
    if (!keyboard || !keyboard->handled || activations != 1) return 1;
    const auto pointer = (*input)->dispatchPointer({PointerAction::down, 0, 1, 5}, frame->hitTest({1, 5}));
    if (!pointer || pointer->target != child || frame->hitTest({24, 5}) == child) return 1;
    if (!(*input)->capturePointer(1, child) || !(*tree)->close() || !released || observer->active()) return 1;
    if ((*input)->focus()->has_value() || (*input)->capturedPointer(1)->has_value()) return 1;
    if ((*input)->dispatchPointer({PointerAction::move, 0, 1, 5}, frame->hitTest({1, 5})) !=
        std::unexpected(ErrorCode::stale_handle)) return 1;
    return (*tree)->resolve(child) == std::unexpected(ErrorCode::stale_handle) ? 0 : 1;
}
