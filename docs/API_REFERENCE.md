# GraphicsUI::Core 오프라인 API 레퍼런스

> **자동 생성 문서:** [PUBLIC_API_INVENTORY.json](PUBLIC_API_INVENTORY.json)에서 `py tools/generate_api_docs.py --write`로 생성됩니다.

- **패키지 / 타깃:** `GraphicsUI` / `GraphicsUI::Core` (`namespace graphics_ui::core`)
- **버전:** `1.0.0` (기본 SDK 모드: `SNAPSHOT`)
- **공개 헤더 수:** `67`개 · **공개 심볼 수:** `655`개
- **관련 문서:** [빠른 시작 튜토리얼](QUICKSTART_TUTORIAL.md) · [지원 매트릭스 및 마이그레이션](MIGRATION_AND_SUPPORT.md) · [API/ABI/SemVer 정책](P19_API_ABI_SEMVER_POLICY.md)

## 1. Foundation, Tree, State & Resources

### [`<graphics-ui/core/component_tree.hpp>`](../include/graphics-ui/core/component_tree.hpp) (7 symbols)

- **class:** `ComponentHandle`, `ComponentTree`
- **struct:** `ComponentInfo`, `ComponentSnapshot`, `ComponentSpec`
- **using:** `ComponentKey`, `ComponentType`

### [`<graphics-ui/core/core.hpp>`](../include/graphics-ui/core/core.hpp) (3 symbols)

- **class:** `ByteBuffer`
- **enum_class:** `ErrorCode`
- **using:** `Result`

### [`<graphics-ui/core/document.hpp>`](../include/graphics-ui/core/document.hpp) (18 symbols)

- **class:** `DocumentSession`
- **struct:** `Document`, `DocumentAnchor`, `DocumentBindingWrite`, `DocumentCommand`, `DocumentCompositionState`, `DocumentField`, `DocumentHost`, `DocumentMountTarget`, `DocumentNode`, `DocumentReloadResult`, `DocumentRule`, `DocumentScrollOffset`, `DocumentSelectorPart`, `DocumentStyle`
- **enum_class:** `DocumentKind`, `DocumentRelation`, `DocumentState`

### [`<graphics-ui/core/document_ir.hpp>`](../include/graphics-ui/core/document_ir.hpp) (10 symbols)

- **struct:** `DocumentIr`, `DocumentIrCommand`, `DocumentIrField`, `DocumentIrResource`, `DocumentNodeSource`, `DocumentSource`, `DocumentSourceSpan`, `DocumentTopology`, `DocumentTopologyNode`
- **enum_class:** `DocumentSourceKind`

### [`<graphics-ui/core/inspection.hpp>`](../include/graphics-ui/core/inspection.hpp) (2 symbols)

- **class:** `ComponentInspector`
- **struct:** `InspectedComponent`

### [`<graphics-ui/core/resources.hpp>`](../include/graphics-ui/core/resources.hpp) (10 symbols)

- **class:** `ResourceDictionary`, `TemplateRegistry`
- **struct:** `ControlTemplate`, `FontResource`, `ResourceAlias`, `ResourceEntry`, `ResourceScopeHandle`, `ThemeSpec`
- **enum_class:** `ResourceKind`
- **using:** `ResourceValue`

### [`<graphics-ui/core/semantic_tree.hpp>`](../include/graphics-ui/core/semantic_tree.hpp) (8 symbols)

- **class:** `SemanticTree`
- **struct:** `SemanticNodeSpec`, `SemanticSnapshot`, `SemanticSnapshotNode`
- **enum_class:** `SemanticAction`, `SemanticRole`, `SemanticState`
- **using:** `SemanticNodeId`

### [`<graphics-ui/core/state_store.hpp>`](../include/graphics-ui/core/state_store.hpp) (13 symbols)

- **class:** `StateField`, `StateReader`, `StateSender`, `StateStore`, `StateSubscription`
- **struct:** `StateBindingField`, `StateBindingSnapshot`, `StateBindingSubscription`, `StateChange`, `StateWrite`
- **enum_class:** `StateSubscriptionStatus`, `StateType`
- **using:** `StateValue`

## 2. Layout, Style, Render, Animation & Text

### [`<graphics-ui/core/animation.hpp>`](../include/graphics-ui/core/animation.hpp) (4 symbols)

- **class:** `VisualAnimation`
- **struct:** `AnimationFrame`
- **enum_class:** `AnimationEasing`
- **using:** `AnimationTime`

### [`<graphics-ui/core/application_host.hpp>`](../include/graphics-ui/core/application_host.hpp) (12 symbols)

- **class:** `ApplicationHost`, `HostCompositionHandle`, `HostWindowHandle`
- **struct:** `HostScrollEvent`, `HostTextEvent`, `HostWindowCallbacks`, `HostWindowContext`, `HostWindowMetrics`, `HostWindowState`
- **enum_class:** `HostScrollUnit`, `HostTextAction`, `LogicalKey`

### [`<graphics-ui/core/input_dispatcher.hpp>`](../include/graphics-ui/core/input_dispatcher.hpp) (16 symbols)

- **class:** `InputDispatcher`
- **struct:** `DispatchResult`, `EventReply`, `KeyChord`, `KeyEvent`, `PointerEvent`, `RoutedEvent`
- **enum_class:** `EventPhase`, `FocusDirection`, `KeyAction`, `KeyModifiers`, `PointerAction`, `PointerButton`
- **using:** `InputEvent`, `KeyCode`, `PointerId`

### [`<graphics-ui/core/layout.hpp>`](../include/graphics-ui/core/layout.hpp) (20 symbols)

- **class:** `LayoutCache`, `LayoutFrame`, `LayoutMeasurement`
- **struct:** `LayoutBox`, `LayoutConstraints`, `LayoutDiagnostics`, `LayoutFailure`, `LayoutIncrementalStats`, `LayoutInsets`, `LayoutIntrinsicDiagnostic`, `LayoutLimits`, `LayoutNode`, `LayoutNodeDiagnostic`, `LayoutPoint`, `LayoutRect`, `LayoutSize`, `LayoutStyle`
- **enum_class:** `LayoutCacheDecision`, `LayoutFailureReason`, `LayoutKind`

### [`<graphics-ui/core/render.hpp>`](../include/graphics-ui/core/render.hpp) (20 symbols)

- **class:** `DisplayList`, `MockRenderer`, `RenderRecording`
- **struct:** `DrawImage`, `DrawText`, `DropShadow`, `FillRect`, `ImageHandle`, `LinearGradient`, `PaintTransform`, `PopClip`, `PushClip`, `RecordedDraw`, `RenderColor`, `RenderNode`, `VisualState`
- **enum_class:** `GradientAxis`
- **using:** `DrawCommand`, `FontId`, `RenderCommand`

### [`<graphics-ui/core/style.hpp>`](../include/graphics-ui/core/style.hpp) (18 symbols)

- **class:** `StyleEngine`, `StyleFrame`
- **struct:** `ResolvedStyleNode`, `StyleChange`, `StyleError`, `StyleFont`, `StyleNode`, `StylePatch`, `StyleProperties`, `StyleRule`, `StyleTokenRef`, `StyleWidth`, `ThemeDefinition`, `ThemeToken`
- **enum_class:** `StyleErrorCode`, `StyleLayer`
- **using:** `StyleResult`, `StyleValue`

### [`<graphics-ui/core/text.hpp>`](../include/graphics-ui/core/text.hpp) (3 symbols)

- **struct:** `TextBoundaries`, `TextFeedbackSpan`
- **enum_class:** `TextFeedbackStyle`

## 3. Advanced UI Controls & Virtualization

### [`<graphics-ui/core/command_bars.hpp>`](../include/graphics-ui/core/command_bars.hpp) (18 symbols)

- **class:** `CommandRegistry`, `RibbonModel`, `StatusBarModel`, `ToolbarModel`
- **struct:** `CommandBarKeyResult`, `CommandSpec`, `RibbonFrame`, `RibbonGroupLayout`, `RibbonGroupSpec`, `RibbonTabSpec`, `StatusBarFrame`, `StatusSegmentLayout`, `StatusSegmentSpec`, `ToolbarFrame`, `ToolbarItemSpec`, `ToolbarVisibleItem`
- **enum_class:** `StatusAlignment`
- **using:** `CommandId`

### [`<graphics-ui/core/controls.hpp>`](../include/graphics-ui/core/controls.hpp) (15 symbols)

- **class:** `Button`, `ComboBox`, `Slider`, `TextInput`, `Toggle`
- **struct:** `ButtonInteraction`, `ComboInteraction`, `ControlVisualState`, `SliderInteraction`, `SliderRange`, `TextEdit`, `TextEditCallbacks`, `TextSelection`, `ToggleInteraction`
- **enum_class:** `TextEditAction`

### [`<graphics-ui/core/data_views.hpp>`](../include/graphics-ui/core/data_views.hpp) (12 symbols)

- **class:** `TableView`, `TreeView`
- **struct:** `TableCellView`, `TableColumn`, `TableFilter`, `TableQuery`, `TableRow`, `TableSort`, `TreeItem`, `TreeRowView`
- **enum_class:** `TableCellKind`
- **using:** `TableCell`

### [`<graphics-ui/core/dialog_tooltip.hpp>`](../include/graphics-ui/core/dialog_tooltip.hpp) (12 symbols)

- **class:** `DialogManager`, `TooltipController`
- **struct:** `DialogCloseInfo`, `DialogInputResult`, `DialogLayoutEntry`, `DialogSpec`, `TooltipFrame`, `TooltipSpec`
- **enum_class:** `DialogModality`, `DialogResultKind`, `TooltipState`
- **using:** `DialogId`

### [`<graphics-ui/core/docking.hpp>`](../include/graphics-ui/core/docking.hpp) (15 symbols)

- **class:** `DockLayout`
- **struct:** `DockAutoHidePane`, `DockDividerBox`, `DockDividerKey`, `DockDragSession`, `DockFloatingBounds`, `DockFloatingPane`, `DockFrame`, `DockGroupBox`, `DockMetrics`, `DockTabBox`
- **enum_class:** `DockAutoHideEdge`, `DockAxis`, `DockSide`
- **using:** `DockPaneId`

### [`<graphics-ui/core/drag_drop.hpp>`](../include/graphics-ui/core/drag_drop.hpp) (8 symbols)

- **class:** `DragDropManager`
- **struct:** `DragDropResult`, `DragPayload`, `DragVisualState`, `DropTargetSpec`
- **enum_class:** `DragOperation`, `DragSessionOutcome`
- **using:** `DragSessionId`

### [`<graphics-ui/core/multi_selection.hpp>`](../include/graphics-ui/core/multi_selection.hpp) (6 symbols)

- **class:** `MultiSelectionModel`
- **struct:** `MultiSelectionOptions`, `SelectionDelta`, `SelectionKeyResult`
- **enum_class:** `HiddenSelectionPolicy`, `SelectionDeltaOp`

### [`<graphics-ui/core/node_graph.hpp>`](../include/graphics-ui/core/node_graph.hpp) (14 symbols)

- **class:** `NodeGraphModel`
- **struct:** `GraphEdgeSpec`, `GraphNodeSpec`, `GraphPortHit`, `GraphPortSpec`, `GraphViewport`, `GraphVisibleEdge`, `GraphVisibleFrame`, `GraphVisibleNode`
- **enum_class:** `GraphPortDirection`, `GraphSelectionMode`
- **using:** `GraphEdgeId`, `GraphNodeId`, `GraphPortId`

### [`<graphics-ui/core/overlay.hpp>`](../include/graphics-ui/core/overlay.hpp) (11 symbols)

- **class:** `OverlayManager`
- **struct:** `MenuBarItem`, `MenuItem`, `MenuMetrics`, `OverlayEventResult`, `OverlayLayerSnapshot`, `OverlayPlacement`, `OverlayRenderStyle`
- **enum_class:** `MenuItemKind`, `OverlayKind`
- **using:** `OverlayId`

### [`<graphics-ui/core/property_grid.hpp>`](../include/graphics-ui/core/property_grid.hpp) (9 symbols)

- **class:** `PropertyGridModel`
- **struct:** `PropertyGridOptions`, `PropertyRowView`, `PropertySchema`, `PropertyTargetEntry`, `PropertyWrite`
- **enum_class:** `PropertyValueKind`
- **using:** `PropertyTargetId`, `PropertyValue`

### [`<graphics-ui/core/scroll.hpp>`](../include/graphics-ui/core/scroll.hpp) (5 symbols)

- **class:** `ListView`, `ScrollView`
- **struct:** `ListRange`, `ListRow`
- **using:** `ListItemKey`

### [`<graphics-ui/core/splitter_tabs.hpp>`](../include/graphics-ui/core/splitter_tabs.hpp) (10 symbols)

- **class:** `SplitterModel`, `TabControlModel`
- **struct:** `SplitterFrame`, `SplitterPaneSpec`, `TabCloseResult`, `TabItem`, `TabKeyResult`
- **enum_class:** `SplitterOrientation`, `TabCloseOutcome`
- **using:** `TabId`

### [`<graphics-ui/core/virtual_canvas.hpp>`](../include/graphics-ui/core/virtual_canvas.hpp) (9 symbols)

- **class:** `VirtualCanvasModel`
- **struct:** `CanvasItemSpec`, `CanvasViewport`, `RealizedCanvasItem`, `RealizedRow`, `RowHitResult`, `VirtualCanvasFrame`, `VirtualRowFrame`
- **using:** `CanvasItemId`

## 4. Text & Code Editing Engine

### [`<graphics-ui/core/code_editor.hpp>`](../include/graphics-ui/core/code_editor.hpp) (9 symbols)

- **class:** `CodeEditorModel`
- **struct:** `CodeEditorCompositionState`, `CodeEditorConfig`, `CodeEditorFoldRange`, `CodeEditorSearchOptions`, `CodeEditorSelection`, `CodeEditorViewportFrame`, `CodeEditorVisibleLine`
- **enum_class:** `CodeEditorMove`

### [`<graphics-ui/core/language_service.hpp>`](../include/graphics-ui/core/language_service.hpp) (17 symbols)

- **class:** `LspClientSession`, `LspFrameDecoder`
- **struct:** `CompletionItem`, `LanguageDiagnostic`, `LanguageLocation`, `LspPosition`, `LspRange`, `LspRequestError`, `LspServerInitialized`, `LspSessionStats`, `VersionedCompletionList`, `VersionedDiagnostics`, `VersionedHoverResult`, `VersionedNavigationResult`
- **enum_class:** `DiagnosticSeverity`, `LspSessionState`
- **using:** `LspEvent`

### [`<graphics-ui/core/syntax.hpp>`](../include/graphics-ui/core/syntax.hpp) (8 symbols)

- **class:** `SyntaxHighlighter`
- **struct:** `SyntaxHighlighterOptions`, `SyntaxLineSpans`, `SyntaxMemoryUsage`, `SyntaxSpan`, `SyntaxSyncResult`
- **enum_class:** `SyntaxLanguage`, `SyntaxTokenKind`

### [`<graphics-ui/core/text_document.hpp>`](../include/graphics-ui/core/text_document.hpp) (10 symbols)

- **class:** `TextDocument`, `TextDocumentSnapshot`
- **struct:** `TextDocumentEdit`, `TextDocumentEditOptions`, `TextDocumentEditResult`, `TextDocumentLineRange`, `TextDocumentMemoryUsage`, `TextDocumentOptions`, `TextDocumentPosition`, `TextDocumentRange`

### [`<graphics-ui/core/workspace_index.hpp>`](../include/graphics-ui/core/workspace_index.hpp) (9 symbols)

- **class:** `WorkspaceCancelToken`, `WorkspaceIndex`
- **struct:** `WorkspaceReplaceResult`, `WorkspaceSearchHit`, `WorkspaceSearchQuery`, `WorkspaceSearchResult`, `WorkspaceSymbol`, `WorkspaceSymbolResult`
- **enum_class:** `WorkspaceSymbolKind`

## 5. IDE, Visual Designer & Game Runtime Models

### [`<graphics-ui/core/build_pipeline.hpp>`](../include/graphics-ui/core/build_pipeline.hpp) (8 symbols)

- **class:** `BuildPipelineModel`
- **struct:** `BuildDiagnostic`, `BuildPreset`, `BuildRunSummary`, `BuildSourceMapEntry`
- **enum_class:** `BuildDiagnosticSeverity`, `BuildRunState`, `BuildStage`

### [`<graphics-ui/core/debugger_dap.hpp>`](../include/graphics-ui/core/debugger_dap.hpp) (9 symbols)

- **class:** `DapFrameDecoder`, `DebugSessionModel`
- **struct:** `DebugBreakpoint`, `DebugSessionSummary`, `DebugStackFrame`, `DebugWatchEntry`
- **enum_class:** `DebugProcessOwnership`, `DebugSessionState`, `DebugStepKind`

### [`<graphics-ui/core/designer_engine.hpp>`](../include/graphics-ui/core/designer_engine.hpp) (5 symbols)

- **class:** `DesignerEngine`
- **struct:** `DesignerNodeSpan`, `DesignerTextPatch`, `DesignerTransactionResult`
- **enum_class:** `DesignerSourceKind`

### [`<graphics-ui/core/game_runtime.hpp>`](../include/graphics-ui/core/game_runtime.hpp) (14 symbols)

- **class:** `GameRuntimeHost`
- **struct:** `GameHostEvent`, `GameRuntimeCapabilities`, `GameUiBudget`, `HudDocumentSpec`, `HudViewportSpec`, `HudWidgetSpec`, `ResolvedHudWidget`, `ResolvedWorldUiItem`, `WorldCameraMatrix`, `WorldUiAnchorSpec`
- **enum_class:** `GameInputOwner`, `GamepadKey`, `HudAnchor`

### [`<graphics-ui/core/ide_workspace.hpp>`](../include/graphics-ui/core/ide_workspace.hpp) (8 symbols)

- **class:** `IdeWorkspaceShell`
- **struct:** `IdeCloseDecision`, `IdeFileEntry`, `IdeOpenDocumentInfo`, `IdeProjectSpec`, `IdeRecentProject`
- **enum_class:** `IdeDocumentLanguage`, `IdeShellMode`

### [`<graphics-ui/core/package_catalog.hpp>`](../include/graphics-ui/core/package_catalog.hpp) (7 symbols)

- **class:** `PackageCatalogModel`
- **struct:** `PackageManifest`, `PackageRecord`, `SemVer`, `TemplateFileSpec`
- **enum_class:** `PackageKind`, `PackageTrustState`

### [`<graphics-ui/core/profiler.hpp>`](../include/graphics-ui/core/profiler.hpp) (7 symbols)

- **class:** `ProfilerSessionModel`
- **struct:** `ProfilerAggregateReport`, `ProfilerFrameSample`, `ProfilerOverheadComparison`, `ProfilerPercentiles`, `ProfilerProvenance`
- **enum_class:** `ProfilerState`

### [`<graphics-ui/core/terminal_git.hpp>`](../include/graphics-ui/core/terminal_git.hpp) (12 symbols)

- **class:** `GitWorkspaceModel`, `TerminalSessionModel`
- **struct:** `GitActionProposal`, `GitDiffLine`, `GitStatusEntry`, `TerminalLine`, `TerminalSessionSummary`
- **enum_class:** `GitActionKind`, `GitDiffLineKind`, `GitFileCode`, `TerminalState`, `TerminalStream`

## 6. Additional Public Headers

### [`<graphics-ui/core/charts.hpp>`](../include/graphics-ui/core/charts.hpp) (6 symbols)

- **struct:** `ChartHitEntry`, `ChartLayout`, `ChartPoint`, `ChartSeries`, `ChartSpec`
- **enum_class:** `ChartKind`

### [`<graphics-ui/core/complex_text.hpp>`](../include/graphics-ui/core/complex_text.hpp) (8 symbols)

- **struct:** `BidiRun`, `ColorGlyphBitmap`, `ComplexTextHit`, `ComplexTextLine`, `ShapedCluster`
- **enum_class:** `JoiningForm`, `ScriptKind`, `TextDirection`

### [`<graphics-ui/core/control_templates.hpp>`](../include/graphics-ui/core/control_templates.hpp) (7 symbols)

- **class:** `ControlTemplateRegistry`
- **struct:** `ControlTemplateRenderContext`, `ThemeCompositionAudit`, `ThemeCompositionSpec`, `ThemeIconPack`
- **enum_class:** `TemplateControlKind`
- **using:** `ControlTemplateRenderer`

### [`<graphics-ui/core/custom_dialog_host.hpp>`](../include/graphics-ui/core/custom_dialog_host.hpp) (1 symbols)

- **class:** `CustomDialogHost`

### [`<graphics-ui/core/data_binding.hpp>`](../include/graphics-ui/core/data_binding.hpp) (10 symbols)

- **class:** `DataBindingHost`, `ObservableCollection`, `ObservableDataContext`, `UiCommandBindingRegistry`
- **struct:** `CollectionChangeEvent`, `UiCommandSpec`, `UiPropertyBindingSpec`
- **enum_class:** `CollectionChangeKind`
- **using:** `CollectionObserver`, `FieldObserver`

### [`<graphics-ui/core/extended_controls.hpp>`](../include/graphics-ui/core/extended_controls.hpp) (24 symbols)

- **class:** `AccordionModel`, `BreadcrumbModel`, `CalendarModel`, `ComboBoxModel`, `CommandPaletteModel`, `DrawerModel`, `FontPickerModel`, `NumericUpDownModel`, `PasswordBoxModel`, `RadioGroupModel`, `RangeSliderModel`, `SpinnerModel`, `ToastNotificationManager`, `WizardModel`
- **struct:** `AccordionSection`, `BreadcrumbSegment`, `CalendarDateTime`, `HsvColor`, `PaletteCommandItem`, `RadioOption`, `ToastItem`, `WizardStep`
- **enum_class:** `DrawerPlacement`, `ToastSeverity`

### [`<graphics-ui/core/extended_layouts.hpp>`](../include/graphics-ui/core/extended_layouts.hpp) (8 symbols)

- **struct:** `AbsoluteLayoutItem`, `ExtendedLayoutResult`, `SplitViewLayoutResult`, `SplitViewOptions`, `UniformGridOptions`, `WrapPanelOptions`
- **enum_class:** `SplitViewDisplayMode`, `WrapOrientation`

### [`<graphics-ui/core/gxml_advanced.hpp>`](../include/graphics-ui/core/gxml_advanced.hpp) (26 symbols)

- **class:** `GcssStyleEngine`, `GxmlBindingEngine`, `GxmlHotReloadController`
- **struct:** `CompiledGxmlPackage`, `GcssAdvancedRule`, `GcssAttributeSelector`, `GcssCompoundSelector`, `GcssExtendedProperties`, `GcssKeyframeStep`, `GcssKeyframes`, `GcssMatchContext`, `GcssMatchNode`, `GcssMediaCondition`, `GcssMediaEnvironment`, `GcssResolvedStyle`, `GcssSelectorStep`, `GcssSpecificity`, `GxmlBindingSpec`, `GxmlEvaluatedNode`, `GxmlTemplateNode`, `GxmlValidationRule`, `GxmlValueConverter`
- **enum_class:** `BindingMode`, `GcssAttrOp`, `GcssCombinator`, `GcssPseudoState`

### [`<graphics-ui/core/gxml_diagnostics.hpp>`](../include/graphics-ui/core/gxml_diagnostics.hpp) (9 symbols)

- **class:** `GxmlDevToolsEngine`, `GxmlToolingMetadata`
- **struct:** `GxmlCompletionItem`, `GxmlDiagnostic`, `GxmlDiagnosticReport`, `GxmlHoverInfo`, `GxmlRenameResult`, `GxmlSourceLocation`
- **enum_class:** `GxmlDiagnosticSeverity`

### [`<graphics-ui/core/native_file_dialog.hpp>`](../include/graphics-ui/core/native_file_dialog.hpp) (7 symbols)

- **class:** `NativeFileDialogHost`, `NativeFileDialogService`
- **struct:** `FileDialogFilter`, `NativeFileDialogResult`, `NativeFileDialogSpec`
- **enum_class:** `FileDialogKind`, `NativeFileDialogStatus`

### [`<graphics-ui/core/official_themes.hpp>`](../include/graphics-ui/core/official_themes.hpp) (0 symbols)

- *(헤더 전용 유틸리티 또는 전방 선언)*

### [`<graphics-ui/core/pdf_export.hpp>`](../include/graphics-ui/core/pdf_export.hpp) (3 symbols)

- **class:** `PdfDocumentBuilder`
- **struct:** `PdfPage`, `PdfPageSize`

### [`<graphics-ui/core/platform_integration.hpp>`](../include/graphics-ui/core/platform_integration.hpp) (5 symbols)

- **class:** `PlatformIntegrationBackend`, `PlatformIntegrationService`
- **struct:** `PlatformCapabilities`, `SystemNotificationSpec`
- **enum_class:** `StandardPathKind`

### [`<graphics-ui/core/render_policy.hpp>`](../include/graphics-ui/core/render_policy.hpp) (3 symbols)

- **class:** `RenderPolicyController`
- **struct:** `RenderPolicyMetrics`
- **enum_class:** `RenderPolicyMode`

### [`<graphics-ui/core/resource_compiler.hpp>`](../include/graphics-ui/core/resource_compiler.hpp) (12 symbols)

- **class:** `AotFormatMigrator`, `ResourceCompiler`, `ResourcePipeline`, `UnifiedAotRuntimeFactory`
- **struct:** `CompiledResourceBundle`, `CompiledResourceEntry`, `ResourceCompileOptions`, `ResourceHotReloadReport`, `ResourceSourceEntry`
- **enum_class:** `AotFormatKind`, `ResourceAssetKind`, `ResourceLoadMode`

### [`<graphics-ui/core/rich_text.hpp>`](../include/graphics-ui/core/rich_text.hpp) (8 symbols)

- **struct:** `MarkdownBlock`, `RichTextDocument`, `RichTextLayout`, `RichTextLayoutOptions`, `RichTextLinkRegion`, `RichTextSpan`
- **enum_class:** `MarkdownBlockKind`, `RichTextStyleFlags`

### [`<graphics-ui/core/specialized_controls.hpp>`](../include/graphics-ui/core/specialized_controls.hpp) (18 symbols)

- **class:** `CodeEditorMinimapModel`, `CompletionPopupModel`, `GraphViewModel`, `ImageViewerModel`, `PlotViewModel`, `RichTextEditorModel`, `TableEditorModel`
- **struct:** `CodeDiagnosticMarker`, `CompletionCandidate`, `GraphEdge`, `GraphNode`, `MinimapBand`, `MinimapFrame`, `PlotPoint`, `PlotSeries`, `RichTextStyleSpan`, `TableCellCoord`
- **enum_class:** `DiagnosticSeverity`

### [`<graphics-ui/core/specialized_ui_controls.hpp>`](../include/graphics-ui/core/specialized_ui_controls.hpp) (6 symbols)

- **class:** `CodeEditorControl`, `GraphViewControl`, `ImageViewerControl`, `PlotViewControl`, `RichTextEditorControl`, `TableEditorControl`

### [`<graphics-ui/core/theme_designer.hpp>`](../include/graphics-ui/core/theme_designer.hpp) (4 symbols)

- **class:** `ThemeDesignerGuiWorkspace`, `ThemeDesignerSession`
- **struct:** `ThemeExplorerEntry`
- **enum_class:** `ThemeColorSlot`

### [`<graphics-ui/core/theme_engine.hpp>`](../include/graphics-ui/core/theme_engine.hpp) (19 symbols)

- **class:** `ThemeManager`
- **struct:** `ResolvedControlVisual`, `SystemThemeSnapshot`, `ThemeChangeEvent`, `ThemeColorPalette`, `ThemeMaterialSpec`, `ThemeMotionSpec`, `ThemePackageManifest`, `ThemeProfile`, `ThemeShape`, `ThemeSpacing`, `ThemeTypography`
- **enum_class:** `ControlShapeStyle`, `EffectQuality`, `HostOsKind`, `MaterialKind`, `ThemeControlState`, `ThemeDensity`, `ThemeVariant`

### [`<graphics-ui/core/theme_package.hpp>`](../include/graphics-ui/core/theme_package.hpp) (1 symbols)

- **struct:** `ThemePackageBundle`

### [`<graphics-ui/core/theme_resource_loader.hpp>`](../include/graphics-ui/core/theme_resource_loader.hpp) (4 symbols)

- **class:** `ThemeResourceLoader`
- **struct:** `GxmlControlTemplateSpec`, `LoadedThemeResource`, `ThemeResourceDocument`

### [`<graphics-ui/core/ui_control_runtime.hpp>`](../include/graphics-ui/core/ui_control_runtime.hpp) (12 symbols)

- **class:** `PropertyMetadataRegistry`, `UiControlHost`
- **struct:** `PropertyMetadata`, `UiCustomDrawContext`, `UiElementSpec`, `UiEvent`, `UiOverlaySurfaceSpec`
- **enum_class:** `UiControlKind`, `UiEventKind`, `UiLayoutMode`
- **using:** `UiCustomDrawCallback`, `UiEventHandler`

### [`<graphics-ui/core/ui_designer_gui.hpp>`](../include/graphics-ui/core/ui_designer_gui.hpp) (7 symbols)

- **class:** `UiDesignerWorkspace`
- **struct:** `DesignerHierarchyNode`, `DesignerInspectorSnapshot`, `DesignerSnapConfig`, `DesignerSourceSyncResult`, `DesignerToolboxItem`
- **enum_class:** `DesignerViewMode`

### [`<graphics-ui/core/unified_dialog.hpp>`](../include/graphics-ui/core/unified_dialog.hpp) (12 symbols)

- **class:** `CustomFileBrowserModel`, `UnifiedDialogService`
- **struct:** `CustomFileBrowserEntry`, `DialogCapabilities`, `UnifiedDialogRequest`, `UnifiedDialogResponse`
- **enum_class:** `DialogFallbackPolicy`, `DialogMode`, `DialogOutcome`, `FileBrowserSortKey`, `UnifiedDialogKind`
- **using:** `CustomDialogExecutor`

### [`<graphics-ui/core/webview_host.hpp>`](../include/graphics-ui/core/webview_host.hpp) (4 symbols)

- **class:** `WebViewBackend`, `WebViewSession`
- **struct:** `WebViewMessage`, `WebViewSecurityPolicy`
