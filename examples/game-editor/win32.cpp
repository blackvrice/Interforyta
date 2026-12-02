#include "../docking/win32_host.hpp"
#include "editor.hpp"
#ifdef GUI_GAME_3D
#include "gpu_viewport.hpp"
#include "../docking/editor_soak.hpp"
#endif

#include <iostream>

namespace {
using namespace graphics_ui::example;
using namespace graphics_ui::example::docking;
using namespace graphics_ui::example::docking::win32;
using namespace graphics_ui::example::game_editor;

class Snapshot {
public:
    explicit Snapshot(const Surface& surface) : window(surface.handle), dpi(surface.dpi) {
        RECT bounds{};
        GetClientRect(window, &bounds);
        try {
            reference = GetDC(window);
            require(reference != nullptr, "Open Win32 Game Editor device context");
            canvas = CreateCompatibleDC(reference);
            bitmap = CreateCompatibleBitmap(reference, bounds.right, bounds.bottom);
            require(canvas && bitmap, "Create the Game Editor pixel snapshot");
            previous = SelectObject(canvas, bitmap);
            require(previous != nullptr && previous != HGDI_ERROR, "Select Game Editor snapshot bitmap");
            SendMessageW(window, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(canvas), PRF_CLIENT);
        } catch (...) {
            release();
            throw;
        }
    }
    ~Snapshot() { release(); }
    Snapshot(const Snapshot&) = delete;
    Snapshot& operator=(const Snapshot&) = delete;

    [[nodiscard]] COLORREF at(LayoutPoint point) const { return GetPixel(canvas, pixel(point.x, dpi), pixel(point.y, dpi)); }
    [[nodiscard]] std::vector<COLORREF> region(LayoutRect area) const {
        const auto bounds = pixels(area, dpi);
        std::vector<COLORREF> values;
        for (auto y = bounds.top; y < bounds.bottom; ++y) {
            for (auto x = bounds.left; x < bounds.right; ++x) values.push_back(GetPixel(canvas, x, y));
        }
        return values;
    }

private:
    void release() noexcept {
        if (previous && previous != HGDI_ERROR) SelectObject(canvas, previous);
        if (bitmap) DeleteObject(bitmap);
        if (canvas) DeleteDC(canvas);
        if (reference) ReleaseDC(window, reference);
    }
    HWND window;
    UINT dpi;
    HDC reference{}, canvas{};
    HBITMAP bitmap{};
    HGDIOBJ previous{};
};

void selfTest(App& app, const Editor& editor, const std::filesystem::path& file) {
    auto& work = app.workspace;
    auto& main = app.main;
    const auto& session = editor.session();
    const auto& document = session.scene();
    constexpr UINT dpi = 120;
    RECT outer{20, 35, 20 + pixel(1100, dpi), 35 + pixel(720, dpi)};
    SendMessageW(main.handle, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&outer));
    require(main.dpi == dpi && work.frame.groups.size() == 5, "Game Editor did not arrange five panels at 125% DPI");

    const auto body = [&](DockPaneId id) {
        const auto found = std::ranges::find(work.frame.groups, id, &DockGroupBox::active);
        require(found != work.frame.groups.end(), "Expected active Game Editor pane");
        return found->content;
    };
    const auto tab = [&](DockPaneId id) {
        const auto found = std::ranges::find(work.frame.tabs, id, &DockTabBox::pane);
        require(found != work.frame.tabs.end(), "Expected Game Editor tab");
        return center(found->bounds);
    };
    const auto marker = [&](EntityId entity) -> std::optional<Marker> {
        const auto markers = sceneMarkers(document, viewportArea(body(scene_pane)));
        const auto found = std::ranges::find(markers, entity, &Marker::entity);
        return found == markers.end() ? std::nullopt : std::optional{*found};
    };
    const auto checkEdit = [&](Action action, EntityId id) {
        const auto& entry = document.console().back();
        require(entry.revision == document.revision() && entry.action == action && entry.entity == id &&
                session.hierarchy.selection() == document.selection() &&
                session.log_rows.itemKey(session.log_rows.itemCount() - 1) == entry.revision,
                "Native panel edit did not synchronize its revision and selection");
    };
    const auto rowPoint = [&](EntityId id, bool disclosure = false) {
        const auto region = hierarchyArea(body(hierarchy_pane));
        const auto index = session.hierarchy.rows().indexOf(id);
        require(index.has_value(), "Hierarchy did not reveal a selected object");
        const auto row = session.hierarchy.visibleRow(*index);
        require(row.has_value(), "Hierarchy object is outside the current window");
        return LayoutPoint{region.x + (disclosure ? 16. * static_cast<double>(row->depth) + 8 : region.width - 5),
                           region.y + row->row.hit_bounds.y + row->row.hit_bounds.height / 2};
    };
    const auto click = [&](LayoutPoint point, WPARAM key = 0) {
        app.addProbeMessage(main, WM_LBUTTONDOWN, point, key);
        app.addProbeMessage(main, WM_LBUTTONUP, point, key);
        SendMessageW(main.handle, synchronize, 0, 0);
        require(app.failure.empty(), app.failure);
    };
    const auto clickAsset = [&](AssetId id) {
        const auto area = assetArea(body(assets_pane));
        const auto index = session.asset_rows.indexOf(id);
        require(index.has_value(), "Asset browser is missing an asset");
        const auto row = session.asset_rows.visibleRow(*index);
        require(row.has_value(), "Asset browser row is not visible");
        click({area.x + 45, area.y + row->hit_bounds.y + row->hit_bounds.height / 2});
    };
    const auto original = Snapshot(main);
    const auto inspector_bounds = body(properties_pane);
    const LayoutRect inspector_name{inspector_bounds.x + 10, inspector_bounds.y + 6, 135, 30};
    const auto before_inspector = original.region(inspector_name);
    const auto console_bounds = body(log_pane);
    const LayoutRect console_pixels{console_bounds.x + 8, console_bounds.y + 30, 190, 110};
    const auto before_log = original.region(console_pixels);
    require(original.at(center(marker(beacon).value().bounds)) == RGB(79, 191, 222) &&
            original.at(rowPoint(beacon)) == RGB(39, 105, 114), "Initial selected scene and hierarchy pixels differ");

    click(rowPoint(stage, true));
    require(!session.hierarchy.rows().indexOf(beacon) && document.selection() == beacon, "Native collapse removed the selection");
    click(center(marker(beacon).value().bounds));
    require(session.hierarchy.rows().indexOf(beacon).has_value(), "Clicking the selected marker did not reopen the hierarchy");
    click(center(marker(crate).value().bounds));
    require(document.selection() == crate && session.hierarchy.rows().indexOf(crate), "Viewport pick did not select and reveal Crate");
    checkEdit(Action::select, crate);
    require(Snapshot(main).region(inspector_name) != before_inspector && Snapshot(main).region(console_pixels) != before_log &&
            Snapshot(main).at(rowPoint(crate)) == RGB(39, 105, 114), "Inspector, Console or Hierarchy did not repaint the selection");

    clickAsset(3);
    click(center(assetButton(body(assets_pane), true)));
    require(document.find(crate)->asset == AssetId{3} && Snapshot(main).at(center(marker(crate).value().bounds)) == RGB(176, 145, 228),
            "Native Asset Browser did not publish the new scene tint");
    checkEdit(Action::asset, crate);
    const auto prior = document.revision();
    clickAsset(4);
    click(center(assetButton(body(assets_pane), true)));
    require(document.revision() == prior && document.find(crate)->asset == AssetId{3} && !session.status().empty(),
            "An incompatible native asset changed the shared revision");

    const auto old_marker = marker(crate).value();
    const auto x_row = propertyAxis(inspector_bounds, 0);
    click({x_row.x + x_row.width - 10, center(x_row).y});
    require(document.find(crate)->position == Position{5, -2, 0} &&
            marker(crate)->bounds.x == old_marker.bounds.x + 16, "Inspector step did not move the actual scene marker");
    checkEdit(Action::position, crate);
    require(Snapshot(main).at({old_marker.bounds.x + 2, center(old_marker.bounds).y}) != RGB(176, 145, 228), "Inspector move left the old scene pixels");
    click(center(visibilityButton(inspector_bounds)));
    require(!marker(crate) && document.selection() == crate && !document.find(crate)->enabled, "Visibility did not remove the selected marker");
    checkEdit(Action::visibility, crate);
    click(center(visibilityButton(inspector_bounds)));
    require(marker(crate).has_value(), "Re-enable did not restore the scene marker");

    click(rowPoint(stage), MK_SHIFT);
    require(document.find(crate)->parent == stage && document.selection() == crate, "Hierarchy Shift-click did not reparent Crate");
    checkEdit(Action::reparent, crate);
    click(rowPoint(stage));
    const auto before_cycle = document.revision();
    click(rowPoint(crate), MK_SHIFT);
    require(document.revision() == before_cycle && document.find(stage)->parent == scene_root && !session.status().empty(), "Native cyclic reparent was published");
    clickAsset(5);
    click(center(assetButton(body(assets_pane), false)));
    const EntityId created = document.selection();
    require(created == 8 && document.find(created)->parent == stage && document.find(created)->asset == AssetId{5} &&
            session.hierarchy.rows().indexOf(created).has_value() && marker(created).has_value(), "Native Asset Browser did not create a selected camera child");
    checkEdit(Action::create, created);

    const auto origin = tab(properties_pane);
    const LayoutPoint outside{work.port.width + 36, 74};
    app.addProbeMessage(main, WM_LBUTTONDOWN, origin);
    app.addProbeMessage(main, WM_MOUSEMOVE, outside);
    app.addProbeMessage(main, WM_LBUTTONUP, outside);
    SendMessageW(main.handle, synchronize, 0, 0);
    require(app.detached.contains(properties_pane), "Inspector did not undock");
    auto& floating = *app.detached.at(properties_pane);
    require(GetWindow(floating.handle, GW_OWNER) == main.handle, "Floating Inspector did not own a real native window");
    RECT outer_floating{};
    GetWindowRect(floating.handle, &outer_floating);
    outer_floating.right = outer_floating.left + pixel(380, 192);
    outer_floating.bottom = outer_floating.top + pixel(320, 192);
    SendMessageW(floating.handle, WM_DPICHANGED, MAKEWPARAM(192, 192), reinterpret_cast<LPARAM>(&outer_floating));
    RECT client{};
    GetClientRect(floating.handle, &client);
    const auto detached_row = propertyAxis({0, 28, logical(client.right, floating.dpi), logical(client.bottom, floating.dpi) - 28}, 0);
    const auto point = LayoutPoint{detached_row.x + detached_row.width - 10, center(detached_row).y};
    const auto old_position = document.find(created)->position;
    SendMessageW(floating.handle, WM_LBUTTONDOWN, 0, MAKELPARAM(pixel(point.x, floating.dpi), pixel(point.y, floating.dpi)));
    SendMessageW(floating.handle, WM_LBUTTONUP, 0, MAKELPARAM(pixel(point.x, floating.dpi), pixel(point.y, floating.dpi)));
    require(floating.dpi == 192 && document.find(created)->position == Position{old_position[0] + 1, old_position[1], old_position[2]},
            "Floating 200% Inspector did not edit the common scene state");
    checkEdit(Action::position, created);

    const auto saved = work.save();
    const auto before_restore = document.revision();
    SendMessageW(main.handle, WM_KEYDOWN, VK_F2, 0);
    require(readLayout(file) == saved, "Game Editor did not save its Dock archive");
    SendMessageW(floating.handle, WM_CLOSE, 0, 0);
    SendMessageW(main.handle, synchronize, 0, 0);
    require(app.detached.empty(), "Inspector did not redock");
    SendMessageW(main.handle, WM_KEYDOWN, VK_F5, 0);
    require(work.save() == saved && app.detached.contains(properties_pane) && document.revision() == before_restore && document.selection() == created,
            "Workspace restoration replaced or invalidated the current scene document");
    SendMessageW(app.detached.at(properties_pane)->handle, WM_CLOSE, 0, 0);
    SendMessageW(main.handle, synchronize, 0, 0);
    click(tab(hierarchy_pane));
    SendMessageW(main.handle, WM_KEYDOWN, VK_DELETE, 0);
    require(!document.find(created) && document.selection() == stage && !session.hierarchy.rows().indexOf(created) && app.failure.empty(),
            "Native deletion left a stale selection or hierarchy row");
    checkEdit(Action::erase, created);
    std::cout << "{\"game_editor_win32\":\"passed\",\"dpi_messages\":[120,192],\"hierarchy_and_viewport_selection\":true,"
                 "\"inspector_console_pixels\":true,\"asset_create_assign\":true,\"parent_and_visibility\":true,"
                 "\"cycle_and_asset_rejection\":true,\"floating_inspector\":true,\"layout_roundtrip\":true,\"subtree_delete\":true}\n";
}
LayoutRect panelBody(const App& app, DockPaneId id) {
    const auto found = std::ranges::find(app.workspace.frame.groups, id, &DockGroupBox::active);
    require(found != app.workspace.frame.groups.end(), "Missing active Game Editor panel");
    return found->content;
}

void clickAt(App& app, LayoutPoint point) {
    app.addProbeMessage(app.main, WM_LBUTTONDOWN, point);
    app.addProbeMessage(app.main, WM_LBUTTONUP, point);
}

void wheelAt(App& app, LayoutPoint point, int delta) {
    POINT position{pixel(point.x, app.main.dpi), pixel(point.y, app.main.dpi)};
    ClientToScreen(app.main.handle, &position);
    SendMessageW(app.main.handle, WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(delta)), MAKELPARAM(position.x, position.y));
    require(app.failure.empty(), app.failure);
}

void graphTestExtent(App& app) {
    RECT outer{20, 35, 20 + pixel(1100, 120), 35 + pixel(720, 120)};
    SendMessageW(app.main.handle, WM_DPICHANGED, MAKEWPARAM(120, 120), reinterpret_cast<LPARAM>(&outer));
}

void verifyGraph(App& app, const Editor& editor, const std::filesystem::path& file = {}) {
    const auto area = graphArea(panelBody(app, graph_pane));
    const auto& graph = editor.nodeGraph();
    const auto revision = editor.session().scene().revision();
    const auto saved_camera = editor.sceneCamera();
    const auto initial = graph.visible(area);
    require(!initial.nodes.empty(), "No visible graph nodes in native pane");
    const auto point = center(initial.nodes.front().bounds);
    clickAt(app, point);
    require(graph.selection() == GraphId{1} && Snapshot(app.main).at({initial.nodes.front().bounds.x + 5, initial.nodes.front().bounds.y + 50}) == RGB(39,105,114),
            "Native graph selection did not paint the active node");
    wheelAt(app, point, WHEEL_DELTA);
    require(graph.scale() > 1 && graph.hit(area, point) == GraphId{1}, "Native graph zoom lost its anchor");
    const auto origin = graph.offset();
    app.addProbeMessage(app.main, WM_LBUTTONDOWN, point);
    app.addProbeMessage(app.main, WM_MOUSEMOVE, {point.x - 28, point.y - 18});
    SendMessageW(app.main.handle, WM_CAPTURECHANGED, 0, 0);
    app.addProbeMessage(app.main, WM_LBUTTONUP, {point.x - 28, point.y - 18});
    require(graph.offset() == origin, "Native canceled graph pan was published");
    app.addProbeMessage(app.main, WM_LBUTTONDOWN, point);
    app.addProbeMessage(app.main, WM_MOUSEMOVE, {point.x - 70, point.y - 24});
    app.addProbeMessage(app.main, WM_LBUTTONUP, {point.x - 70, point.y - 24});
    require(graph.offset() != origin && graph.selection() == GraphId{1} && editor.sceneCamera() == saved_camera &&
            editor.session().scene().revision() == revision, "Graph input leaked into the scene or lost its selection");
    if (!file.empty()) {
        SendMessageW(app.main.handle, WM_KEYDOWN, VK_F2, 0);
        require(readLayout(file) == app.workspace.save(), "Graph workspace did not save");
        SendMessageW(app.main.handle, WM_KEYDOWN, VK_F5, 0);
        require(graph.selection() == GraphId{1} && graph.offset() != origin, "Dock restoration reset graph state");
    }
    std::cout << "{\"game_graph_win32\":\"passed\",\"selection\":true,\"zoom_anchor\":true,\"pan\":true,\"capture_cancel\":true,\"scene_isolated\":true}\n";
}

#ifdef GUI_GAME_3D
namespace sdk = graphics_ui::sdk;
template<class T> T must3D(sdk::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

void verifyDepth(sdk::Renderer& renderer, bool validation) {
    constexpr RenderColor near_color{220, 40, 65, 255}, far_color{35, 75, 220, 255}, clear{0, 0, 0, 255};
    const std::array<sdk::ViewportVertex3D, 6> vertices{{{-.7f,-.7f,.2f,1,near_color},{.7f,-.7f,.2f,1,near_color},{0,.7f,.2f,1,near_color},
        {-.7f,-.7f,.8f,1,far_color},{.7f,-.7f,.8f,1,far_color},{0,.7f,.8f,1,far_color}}};
    constexpr sdk::OffscreenTarget target{64, 48, sdk::Format::rgba8_unorm, clear};
    const auto invalid = renderer.renderDepthViewport(vertices, std::array{0U, 2U, 9U}, target);
    require(!invalid && invalid.error().code == sdk::ErrorCode::invalid_argument, "Invalid 3D index accepted");
    auto first = must3D(renderer.renderDepthViewport(vertices, std::array{0U,1U,2U,3U,4U,5U}, target));
    const auto first_ticket = must3D(renderer.submitFrame({}, target, {1., sdk::ViewportLayer{first,{0,0,64,48}}}));
    first = {};
    auto second = must3D(renderer.renderDepthViewport(vertices, std::array{3U,4U,5U,0U,1U,2U}, target));
    const auto second_ticket = must3D(renderer.submitFrame({}, target, {1., sdk::ViewportLayer{second,{0,0,64,48}}}));
    const auto reference_ticket = must3D(renderer.submitFrame({}, target, {2., sdk::ViewportLayer{second,{0,0,32,24}}}));
    second = {};
    const auto reference = must3D(renderer.finishFrame(reference_ticket));
    const auto b = must3D(renderer.finishFrame(second_ticket)), a = must3D(renderer.finishFrame(first_ticket));
    require(a.pixels == b.pixels && a.pixels[24 * 64 + 32] == near_color && a.pixels.front() == clear &&
        (!validation || (a.validation_errors == 0 && b.validation_errors == 0)), "D32 depth, submission order, ownership or validation failed");
    require(reference.pixels == a.pixels && a.statistics.draw_calls == 1 && reference.statistics.draw_calls == 2 &&
        (!validation || reference.validation_errors == 0), "Opaque full-size viewport differs from the general composition reference");
}

void verify3D(App& app, const Editor& editor, GpuViewport& gpu, bool validation) {
    app.sync();
    if (!gpu.window()) { std::wcerr << gpu.status() << L'\n'; throw std::runtime_error("3D swapchain did not initialize"); }
    auto& renderer = gpu.device();
    require(renderer.selection().capabilities.depth_viewport, "Depth viewport was not advertised");
    verifyDepth(renderer, validation);
    // The graph changes UI state only, and cannot trigger a redundant scene submission.
    graphTestExtent(app);
    const auto graph_before = gpu.presentations();
    verifyGraph(app, editor);
    require(gpu.presentations() == graph_before, "Graph input caused redundant GPU scene submissions");
    const auto& graph = editor.nodeGraph();
    const auto scene_area = viewportArea(panelBody(app, scene_pane));
    const auto graph_area = graphArea(panelBody(app, graph_pane));
    wheelAt(app, center(graph_area), WHEEL_DELTA);
    require(gpu.presentations() == graph_before, "Graph wheel caused GPU scene redraw");
    const auto graph_scale = graph.scale();
    const auto graph_origin = graph.offset();
    const auto& document = editor.session().scene();
    const auto boxes = sceneBoxes(document);
    const auto crate_box = std::ranges::find(boxes, crate, &SceneBox::id);
    require(crate_box != boxes.end(), "Missing 3D Crate");
    const auto pick = projectPixel(editor.sceneCamera(), scene_area, crate_box->center);
    require(pick.has_value(), "Crate was projected outside initial viewport");
    clickAt(app, *pick);
    require(document.selection() == crate && editor.session().hierarchy.selection() == crate &&
        graph.selection() == GraphId{1} && graph.offset() == graph_origin, "3D pick did not publish the common selection or altered graph state");
    const auto old = must3D(renderer.finishFrame(gpu.capture()));
    const auto nonbackground = std::ranges::count_if(old.pixels, [](RenderColor color) { return color != RenderColor{17,24,35,255}; });
    require(nonbackground > 100 && (!validation || old.validation_errors == 0), "3D scene did not draw visible pixels");
    const auto sample = projectPixel(editor.sceneCamera(), {0, 0, static_cast<double>(old.width), static_cast<double>(old.height)}, crate_box->center);
    require(sample.has_value(), "Picked cube was not projected on the actual target");
    const auto color = old.pixels[static_cast<std::size_t>(sample->y) * old.width + static_cast<std::size_t>(sample->x)];
    require(color.red > color.blue + 40, "The picked cube does not occupy its projected GPU pixels");
    const auto camera_before = editor.sceneCamera();
    const auto point = center(scene_area);
    app.addProbeMessage(app.main, WM_LBUTTONDOWN, point);
    app.addProbeMessage(app.main, WM_MOUSEMOVE, {point.x + 55, point.y + 30});
    app.addProbeMessage(app.main, WM_LBUTTONUP, {point.x + 55, point.y + 30});
    wheelAt(app, point, WHEEL_DELTA);
    require(editor.sceneCamera() != camera_before && editor.sceneCamera().distance < camera_before.distance && graph.scale() == graph_scale &&
        graph.offset() == graph_origin, "3D orbit/dolly input leaked into the graph");
    const auto changed = must3D(renderer.finishFrame(gpu.capture()));
    require(changed.pixels != old.pixels && (!validation || changed.validation_errors == 0), "Camera did not change actual GPU pixels");
    const auto before_cancel = editor.sceneCamera();
    app.addProbeMessage(app.main, WM_LBUTTONDOWN, point);
    app.addProbeMessage(app.main, WM_MOUSEMOVE, {point.x + 40, point.y});
    SendMessageW(app.main.handle, WM_CAPTURECHANGED, 0, 0);
    app.addProbeMessage(app.main, WM_LBUTTONUP, {point.x + 40, point.y});
    require(editor.sceneCamera() == before_cancel, "Capture loss did not restore the camera");
    const auto previous_extent = gpu.capture();
    const auto previous_child = gpu.window();
    RECT outer{};
    GetWindowRect(app.main.handle, &outer);
    require(SetWindowPos(app.main.handle, nullptr, 0, 0, outer.right - outer.left + 96, outer.bottom - outer.top + 45,
        SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER) != 0, "Resize the 3D host");
    const auto stale_extent = renderer.finishFrame(previous_extent);
    require(!stale_extent && stale_extent.error().code == sdk::ErrorCode::stale_frame && gpu.window() == previous_child,
        "3D resize failed to retire old backbuffer tickets");
    const auto pending = gpu.capture();
    const auto tab = std::ranges::find(app.workspace.frame.tabs, scene_pane, &DockTabBox::pane)->bounds;
    const LayoutPoint outside{app.workspace.port.width + 40, 70};
    app.addProbeMessage(app.main, WM_LBUTTONDOWN, center(tab));
    app.addProbeMessage(app.main, WM_MOUSEMOVE, outside);
    app.addProbeMessage(app.main, WM_LBUTTONUP, outside);
    SendMessageW(app.main.handle, synchronize, 0, 0);
    require(app.detached.contains(scene_pane) && gpu.window(), "3D viewport did not undock");
    const HWND floating = app.detached.at(scene_pane)->handle;
    require(GetParent(gpu.window()) == floating, "GPU child is not owned by the floating pane");
    const auto stale = renderer.finishFrame(pending);
    require(!stale && stale.error().code == sdk::ErrorCode::stale_frame, "Undocking kept an invalid old surface ticket");
    const auto floated = must3D(renderer.finishFrame(gpu.capture()));
    require(!floated.pixels.empty() && (!validation || floated.validation_errors == 0), "Floating GPU surface did not render");
    SendMessageW(floating, WM_CLOSE, 0, 0);
    SendMessageW(app.main.handle, synchronize, 0, 0);
    require(gpu.window() && GetParent(gpu.window()) == app.main.handle && !IsWindow(floating), "3D pane did not redock");
    const auto adapter = renderer.selection().adapter->name;
    const auto fingerprint = renderer.selection().sdk_fingerprint;
    const auto child = gpu.window();
    (void)gpu.capture();
    SendMessageW(app.main.handle, WM_CLOSE, 0, 0);
    require(!app.main.handle && !gpu.window() && !IsWindow(child) && app.failure.empty(), "Closing the editor leaked the 3D surface");
    std::cout << "{\"game_3d\":\"passed\",\"adapter\":\"" << adapter << "\",\"sdk_fingerprint\":\"" << fingerprint
        << "\",\"validation\":" << std::boolalpha << validation << ",\"depth_order\":true,\"pick_orbit_dolly\":true,\"input_isolated\":true,"
        << "\"drawn_pixels\":" << nonbackground << ",\"resize\":true,\"floating_lifetime\":true,\"close\":true}\n";
}

void soakGame(App& app, const Editor& editor, GpuViewport& gpu, docking::soak::Settings settings, bool validation) {
    namespace stress = docking::soak;
    graphTestExtent(app);
    require(gpu.window() != nullptr, "Game soak requires a real D3D12 child");
    const auto& document = editor.session().scene();
    const auto& graph = editor.nodeGraph();
    const auto original_camera = editor.sceneCamera();
    const auto original_position = document.find(crate)->position;
    const auto pick = [&](EntityId id) {
        const auto boxes = sceneBoxes(document);
        const auto found = std::ranges::find(boxes, id, &SceneBox::id);
        require(found != boxes.end(), "Workload target is missing");
        const auto projected = projectPixel(editor.sceneCamera(), viewportArea(stress::body(app, scene_pane)), found->center);
        require(projected.has_value(), "Workload target is outside the viewport");
        stress::click(app, *projected);
        require(document.selection() == id && editor.session().hierarchy.selection() == id, "Workload pick did not select the common entity");
    };
    const auto capture = [&] {
        auto image = must3D(gpu.device().finishFrame(gpu.capture()));
        require(!validation || image.validation_errors == 0, "Game soak D3D12 validation errors");
        return image;
    };
    pick(beacon);
    SendMessageW(app.main.handle, WM_KEYDOWN, VK_F2, 0);
    const auto baseline = app.workspace.save();
    const auto baseline_pixels = capture();
    const auto cycle = [&]() -> std::uint64_t {
        const auto revision = document.revision();
        const auto presents = gpu.presentations();
        const auto graph_region = graphArea(stress::body(app, graph_pane));
        const auto first = graph.visible(graph_region).nodes.front();
        const auto center_node = center(first.bounds);
        stress::click(app, center_node);
        wheelAt(app, center_node, WHEEL_DELTA);
        stress::drag(app, center_node, {center_node.x - 45, center_node.y - 15});
        SendMessageW(app.main.handle, WM_KEYDOWN, VK_HOME, 0);
        require(graph.selection() == GraphId{1} && graph.scale() == 1. && document.revision() == revision &&
            editor.sceneCamera() == original_camera && gpu.presentations() == presents, "Graph workload leaked input into the 3D renderer");

        pick(crate);
        const auto axis = propertyAxis(stress::body(app, properties_pane), 0);
        stress::click(app, {axis.x + axis.width - 10, center(axis).y});
        require(document.find(crate)->position[0] == original_position[0] + 1, "Soak property change did not reach scene");
        stress::click(app, {axis.x + axis.width - 43, center(axis).y});
        require(document.find(crate)->position == original_position, "Soak inverse property edit failed");
        stress::click(app, center(assetButton(stress::body(app, assets_pane), false)));
        const auto created = document.selection();
        require(created > lamp && document.find(created)->parent == crate && document.entities().size() == 8, "Soak asset creation did not publish");
        stress::click(app, stress::tab(app, hierarchy_pane));
        SendMessageW(app.main.handle, WM_KEYDOWN, VK_DELETE, 0);
        require(!document.find(created) && document.selection() == crate && document.entities().size() == 7, "Soak deletion lost shared selection or retained entity");

        const auto point = center(viewportArea(stress::body(app, scene_pane)));
        stress::drag(app, point, {point.x + 35, point.y + 22});
        wheelAt(app, point, WHEEL_DELTA);
        const auto moved = capture();
        require(moved.pixels != baseline_pixels.pixels && editor.sceneCamera() != original_camera, "Soak scene input did not render a changed frame");
        SendMessageW(app.main.handle, WM_KEYDOWN, VK_HOME, 0);
        require(editor.sceneCamera() == original_camera, "Soak camera reset failed");
        pick(beacon);
        const auto floated = settings.fixed_surface_diagnostic ? stress::exerciseFixedSurface(app, gpu) : stress::exerciseSurface(app, gpu, scene_pane);
        require(!floated.pixels.empty() && (!validation || floated.validation_errors == 0), "Soak floating scene readback failed");
        const auto restored = capture();
        require(restored.width == baseline_pixels.width && restored.height == baseline_pixels.height && restored.pixels == baseline_pixels.pixels &&
            app.workspace.save() == baseline && document.selection() == beacon && document.console().size() <= console_limit,
            "Game cycle did not restore reference pixels, scene and layout");
        return restored.pixels.size();
    };
    stress::run("game", app, gpu, settings, validation, cycle);
}
#endif
} // namespace

int wmain(int argc, wchar_t** argv) try {
    if (argc >= 2) {
        const std::wstring_view arg = argv[1];
        if (arg == L"--graph" || arg == L"--verify-graph") {
            const bool test = arg == L"--verify-graph";
            require((test && argc == 3) || (!test && (argc == 2 || (argc == 4 && std::wstring_view(argv[2]) == L"--layout"))), "Invalid graph workspace arguments");
            const std::filesystem::path file = argc == 2 ? std::filesystem::path{} : std::filesystem::path(argv[argc - 1]);
            SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
            Editor editor;
            App app(test, file, makeWorkspace(true), graph_labels, L"GraphicsUI Game Editor · Graph", &editor);
            if (!test) return run();
            graphTestExtent(app);
            verifyGraph(app, editor, file);
            return 0;
        }
#ifdef GUI_GAME_3D
        if (arg == L"--3d" || arg == L"--verify-3d" || arg == L"--soak-3d") {
            const bool soak = arg == L"--soak-3d";
            const bool test = soak || arg == L"--verify-3d";
            sdk::Options options;
            options.reuse_viewport_textures = true;
            std::filesystem::path file;
            docking::soak::Settings settings;
            int index = 2;
            if (soak) {
                require(argc >= 3, "Specify a Game soak output directory");
                file = std::filesystem::absolute(argv[index++]);
                std::filesystem::create_directories(file);
                file /= L"game-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".layout";
            }
            for (; index < argc; ++index) {
                const std::wstring_view option = argv[index];
                if (option == L"--warp") options.adapter_class = sdk::AdapterClass::software;
                else if (option == L"--validation") options.validation = true;
                else if (option == L"--reuse-composition-targets") {
                    options.reuse_composition_targets = true;
                    settings.reuse_composition_targets = true;
                }
                else if (option == L"--reuse-upload-buffers") {
                    options.reuse_upload_buffers = true;
                    settings.reuse_upload_buffers = true;
                }
                else if (option == L"--reuse-command-lists") {
                    options.reuse_command_lists = true;
                    settings.reuse_command_lists = true;
                }
                else if (option == L"--batch-clipped-glyphs") options.batch_clipped_glyphs = settings.batch_clipped_glyphs = true;
                else if (option == L"--reuse-prepared-geometry") options.reuse_prepared_geometry = settings.reuse_prepared_geometry = true;
                else if (soak && option == L"--fixed-surface-diagnostic") settings.fixed_surface_diagnostic = true;
                else if (soak && option == L"--allow-driver-user-plus-one") settings.allow_driver_user_plus_one = true;
                else if (soak && option == L"--product-baseline" && index + 1 < argc) {
                    settings.baseline_cycles = docking::soak::secondsArgument(argv[++index]);
                    settings.fixed_surface_diagnostic = true;
                }
                else if (soak && option == L"--active-seconds" && index + 1 < argc) settings.active_seconds = docking::soak::secondsArgument(argv[++index]);
                else if (soak && option == L"--idle-seconds" && index + 1 < argc) settings.idle_seconds = docking::soak::secondsArgument(argv[++index]);
                else if (soak && option == L"--warmup" && index + 1 < argc) settings.warmup_cycles = docking::soak::secondsArgument(argv[++index]);
                else if (!test && option == L"--layout" && index + 1 < argc) file = argv[++index];
                else throw std::runtime_error("Invalid 3D workspace option");
            }
            SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
            GpuViewport gpu(options);
            Editor editor(&gpu);
            App app(test, file, makeWorkspace(true), graph_labels, L"GraphicsUI Game Editor · 3D", &editor);
            app.sync();
            if (!test) return run();
            if (soak) soakGame(app, editor, gpu, settings, options.validation);
            else verify3D(app, editor, gpu, options.validation);
            return 0;
        }
#endif
    }
    const auto [test, file] = options(argc, argv, "Usage: gui_game_editor_win32 [--layout file | --verify file]");
    Editor editor;
    App app(test, file, makeWorkspace(), game_labels, L"GraphicsUI Game Editor", &editor);
    if (!test) return run();
    selfTest(app, editor, file);
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
