#include "../docking/win32_host.hpp"
#include "editor.hpp"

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
} // namespace

int wmain(int argc, wchar_t** argv) try {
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
