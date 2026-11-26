#include "editor.hpp"
#include "../docking/win32_host.hpp"

#ifdef GUI_GAME_3D
#include "gpu_viewport.hpp"
#endif

namespace graphics_ui::example::game_editor {
namespace {
namespace native = docking::win32;
using docking::contains;
constexpr COLORREF panel = RGB(23, 29, 41), raised = RGB(34, 43, 59), edge = RGB(50, 64, 81),
    ink = RGB(229, 238, 250), subdued = RGB(161, 179, 202), accent = RGB(103, 226, 222), selected = RGB(39, 105, 114);
constexpr double row_height = 24;

std::wstring wide(std::string_view text) {
    if (text.empty()) return {};
    const auto count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    require(count > 0, "Convert the scene label to UTF-16");
    std::wstring value(static_cast<std::size_t>(count), L'\0');
    require(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), value.data(), count) == count,
            "Copy the scene label");
    return value;
}

struct Painter {
    HDC dc;
    UINT dpi;

    void fill(LayoutRect box, COLORREF color) const {
        if (box.width > 0 && box.height > 0) native::fill(dc, native::pixels(box, dpi), color);
    }
    void text(LayoutRect box, std::wstring_view value, COLORREF color = ink) const {
        if (box.width <= 1 || box.height <= 1 || value.empty()) return;
        auto area = native::pixels(box, dpi);
        SetTextColor(dc, color);
        DrawTextW(dc, value.data(), static_cast<int>(value.size()), &area,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    void text(LayoutRect box, std::string_view value, COLORREF color = ink) const { text(box, wide(value), color); }
    void button(LayoutRect box, std::wstring_view label, bool active = true) const {
        fill(box, raised);
        box.x += 7;
        box.width -= 12;
        text(box, label, active ? ink : subdued);
    }
};

struct ClipRegion {
    HDC dc;
    int saved;
    ClipRegion(const Painter& draw, LayoutRect area) : dc(draw.dc), saved(SaveDC(dc)) {
        require(saved != 0, "Save the panel clip");
        const auto rect = native::pixels(area, draw.dpi);
        IntersectClipRect(dc, rect.left, rect.top, rect.right, rect.bottom);
    }
    ~ClipRegion() { RestoreDC(dc, saved); }
};

LayoutRect line(LayoutRect pane, double top, double height = 24) {
    return {pane.x + 10, pane.y + top, std::max(0., pane.width - 20), height};
}

LayoutRect translated(LayoutRect box, LayoutRect area) {
    box.x += area.x;
    box.y += area.y;
    return box;
}

LayoutPoint local(LayoutPoint pos, LayoutRect area) { return {pos.x - area.x, pos.y - area.y}; }
LayoutRect groupButton(LayoutRect pane) { return line(pane, 4, 26); }
LayoutRect deleteButton(LayoutRect pane) { return line(pane, 282, 28); }
LayoutRect consoleArea(LayoutRect pane) { return line(pane, 30, std::max(0., pane.height - 37)); }

std::array<LayoutRect, 2> steps(LayoutRect row) {
    const auto width = std::min(30., std::max(0., (row.width - 6) / 3));
    return {{{row.x + row.width - 2 * width - 3, row.y, width, row.height},
             {row.x + row.width - width, row.y, width, row.height}}};
}

COLORREF tint(const std::array<std::uint8_t, 3>& color) { return RGB(color[0], color[1], color[2]); }
} // namespace

LayoutRect hierarchyArea(LayoutRect pane) { return line(pane, 35, std::max(0., pane.height - 65)); }
LayoutRect viewportArea(LayoutRect pane) { return line(pane, 34, std::max(0., pane.height - 66)); }
LayoutRect assetArea(LayoutRect pane) { return line(pane, 28, std::max(0., pane.height - 67)); }
LayoutRect graphArea(LayoutRect pane) { return line(pane, 32, std::max(0., pane.height - 62)); }
LayoutRect propertyAxis(LayoutRect pane, std::size_t axis) { return line(pane, 140 + 35 * static_cast<double>(axis), 29); }
LayoutRect visibilityButton(LayoutRect pane) { return line(pane, 250, 28); }

LayoutRect assetButton(LayoutRect pane, bool assign) {
    const auto full = line(pane, pane.height - 34, 28);
    const auto width = std::max(0., (full.width - 5) / 2);
    return {full.x + (assign ? width + 5 : 0), full.y, width, full.height};
}

void Editor::selectEntity(EntityId id) {
    const auto previous = state.scene().selection();
    if (state.edit([&](Scene& model) { return model.select(id); }) && previous == id) state.revealSelection();
}

void Editor::deleteSelected() {
    (void)state.edit([](Scene& model) { return model.erase(model.selection()); });
}

void Editor::createGroup() {
    (void)state.edit([](Scene& model) { return model.create(model.selection(), Kind::group, "Group"); });
}

void Editor::resizeHierarchy(LayoutRect region) const {
    checked(state.hierarchy.resize({region.width, region.height}, row_height), "Size the scene hierarchy");
}

void Editor::resizeAssets(LayoutRect region) const {
    checked(state.asset_rows.resize({region.width, region.height}, row_height), "Size the asset browser");
}

void Editor::resizeConsole(LayoutRect region) const {
    const auto& scroll = state.log_rows.scroll();
    const auto follows = scroll.offset().y + scroll.viewport().height >= scroll.content().height;
    checked(state.log_rows.resize({region.width, region.height}, row_height), "Size the console");
    if (follows && !state.scene().console().empty()) checked(state.log_rows.reveal(state.scene().console().back().revision), "Follow console resize");
}

bool Editor::press(DockPaneId pane, LayoutRect area, LayoutPoint point, bool shift) {
    state.refresh();
    if (pane == graph_pane) {
        const auto region = graphArea(area);
        if (!contains(region, point)) return false;
        graph.press(region, point);
        graph_gesture = true;
        return true;
    } else if (pane == hierarchy_pane) {
        if (contains(groupButton(area), point)) {
            createGroup();
            return false;
        }
        const auto region = hierarchyArea(area);
        resizeHierarchy(region);
        const auto hit = state.hierarchy.rows().hitTest(local(point, region));
        if (!hit) return false;
        const auto row = state.hierarchy.visibleRow(hit->index);
        if (!row) return false;
        const auto level = 16. * static_cast<double>(row->depth);
        if (shift) (void)state.edit([&](Scene& model) { return model.reparent(model.selection(), row->row.key); });
        else if (row->has_children && local(point, region).x >= level && local(point, region).x < level + 20)
            checked(state.hierarchy.setExpanded(row->row.key, !row->expanded), "Toggle hierarchy disclosure");
        else selectEntity(row->row.key);
    } else if (pane == scene_pane) {
        const auto region = viewportArea(area);
        if (contains(region, point)) {
#ifdef GUI_GAME_3D
            if (viewport) {
                scene_gesture = SceneGesture{region, point, camera_state};
                return true;
            }
#endif
            const auto markers = sceneMarkers(state.scene(), region);
            selectEntity(pickMarker(markers, point).value_or(scene_root));
        }
    } else if (pane == assets_pane) {
        if (contains(assetButton(area, false), point)) (void)state.createAsset();
        else if (contains(assetButton(area, true), point)) (void)state.assignAsset();
        else {
            const auto region = assetArea(area);
            resizeAssets(region);
            if (const auto hit = state.asset_rows.hitTest(local(point, region))) checked(state.asset_rows.select(hit->key), "Select asset");
        }
    } else if (pane == properties_pane) {
        const auto id = state.scene().selection();
        const auto* entity = state.scene().find(id);
        if (!entity || id == scene_root) return false;
        for (std::size_t axis = 0; axis < entity->position.size(); ++axis) {
            const auto buttons = steps(propertyAxis(area, axis));
            for (std::size_t step = 0; step < buttons.size(); ++step) {
                if (!contains(buttons[step], point)) continue;
                auto position = entity->position;
                position[axis] += step == 0 ? -1 : 1;
                (void)state.edit([&](Scene& model) { return model.setPosition(id, position); });
                return false;
            }
        }
        if (contains(visibilityButton(area), point)) (void)state.edit([&](Scene& model) { return model.setEnabled(id, !entity->enabled); });
        else if (contains(deleteButton(area), point)) deleteSelected();
    }
    return false;
}

void Editor::motion(LayoutPoint point) {
    if (graph_gesture) graph.motion(point);
    else if (scene_gesture) {
        const double dx = point.x - scene_gesture->start.x, dy = point.y - scene_gesture->start.y;
        scene_gesture->moved = scene_gesture->moved || std::hypot(dx, dy) >= 5;
        if (scene_gesture->moved) {
            camera_state = scene_gesture->original;
            camera_state.orbit(-dx * .008, dy * .008);
        }
    }
}

void Editor::release(LayoutPoint point) {
    if (graph_gesture) {
        graph.release(point);
        graph_gesture = false;
    } else if (scene_gesture) {
        motion(point);
        const auto edit = *std::exchange(scene_gesture, std::nullopt);
        if (!edit.moved && contains(edit.region, point))
            selectEntity(pick3D(sceneBoxes(state.scene()), camera_state, edit.region, point).value_or(scene_root));
    }
}

void Editor::cancel() {
    if (graph_gesture) graph.cancel();
    if (scene_gesture) camera_state = scene_gesture->original;
    graph_gesture = false;
    scene_gesture.reset();
}

void Editor::wheel(DockPaneId pane, LayoutRect area, LayoutPoint point, int delta, bool, bool) {
    state.refresh();
    const auto scroll = -static_cast<double>(delta) / WHEEL_DELTA * row_height * 3;
    if (pane == graph_pane) graph.zoomAt(graphArea(area), point, std::pow(1.2, static_cast<double>(delta) / WHEEL_DELTA));
#ifdef GUI_GAME_3D
    else if (pane == scene_pane && viewport && contains(viewportArea(area), point))
        camera_state.dolly(std::pow(1.15, -static_cast<double>(delta) / WHEEL_DELTA));
#endif
    else if (pane == hierarchy_pane) {
        resizeHierarchy(hierarchyArea(area));
        checked(state.hierarchy.scrollTo(state.hierarchy.rows().scroll().offset().y + scroll), "Scroll hierarchy rows");
    } else if (pane == assets_pane) {
        resizeAssets(assetArea(area));
        checked(state.asset_rows.scrollBy(scroll), "Scroll asset rows");
    } else if (pane == log_pane) {
        resizeConsole(consoleArea(area));
        checked(state.log_rows.scrollBy(scroll), "Scroll console entries");
    }
}

void Editor::key(DockPaneId pane, WPARAM key) {
    state.refresh();
    if (pane == graph_pane) {
        if (key == VK_HOME) graph.reset();
        return;
    }
#ifdef GUI_GAME_3D
    if (pane == scene_pane && viewport && key == VK_HOME) { camera_state = {}; return; }
#endif
    if (pane != hierarchy_pane && pane != scene_pane && pane != properties_pane) return;
    if (key == VK_DELETE) deleteSelected();
    else if (pane == hierarchy_pane) {
        const auto& rows = state.hierarchy.rows();
        if (!rows.itemCount()) return;
        const auto index = rows.indexOf(state.scene().selection()).value_or(0);
        if (key == VK_UP || key == VK_DOWN) {
            const auto next = key == VK_UP ? (index ? index - 1 : 0) : std::min(index + 1, rows.itemCount() - 1);
            selectEntity(*rows.itemKey(next));
        } else if (key == VK_INSERT) createGroup();
    }
}

#ifdef GUI_GAME_3D
DockPaneId Editor::nativePane() const noexcept { return viewport ? scene_pane : 0; }
void Editor::refreshNativePane(HWND root, std::optional<docking::NativePane> pane) {
    if (viewport) viewport->refresh(root, pane, pane ? viewportArea(pane->area) : LayoutRect{}, state.scene(), camera_state);
}
void Editor::releaseNativePane(HWND surface) noexcept { if (viewport) viewport->release(surface); }
#endif

void Editor::paint(DockPaneId pane, LayoutRect area, HDC dc, UINT dpi) const {
    state.refresh();
    const Painter draw{dc, dpi};
    const auto& scene = state.scene();
    const auto* entity = scene.find(scene.selection());
    draw.fill(area, panel);
    if (pane == graph_pane) {
        const auto region = graphArea(area);
        const auto frame = graph.visible(region);
        const auto selection = graph.selection();
        draw.text(line(area, 4), L"10,000 nodes · " + std::to_wstring(frame.nodes.size()) + L" visible" +
            (selection ? L" · Node " + std::to_wstring(*selection) : std::wstring{}), subdued);
        draw.text(line(area, area.height - 27), L"Click to select · Drag to pan · Wheel to zoom · Home to reset", subdued);
        draw.fill(region, RGB(17, 24, 35));
        const ClipRegion clipped(draw, region);
        for (const auto& link : frame.edges) {
            draw.fill({std::min(link.start.x, link.end.x), std::min(link.start.y, link.end.y),
                std::max(1., std::abs(link.end.x - link.start.x)), std::max(1., std::abs(link.end.y - link.start.y))}, RGB(87, 119, 148));
        }
        for (const auto& node : frame.nodes) {
            draw.fill(node.bounds, selection == node.id ? selected : raised);
            draw.fill({node.bounds.x, node.bounds.y, node.bounds.width, std::min(4., node.bounds.height)}, selection == node.id ? accent : RGB(79, 137, 168));
            if (graph.scale() >= .45) draw.text({node.bounds.x + 6, node.bounds.y + 4, node.bounds.width - 12, node.bounds.height - 8}, L"Node " + std::to_wstring(node.id));
        }
    } else if (pane == hierarchy_pane) {
        draw.button(groupButton(area), L"+ Group");
        draw.text(line(area, area.height - 27), L"Shift-click a parent to reparent", subdued);
        const auto region = hierarchyArea(area);
        resizeHierarchy(region);
        const ClipRegion clipped(draw, region);
        const auto range = state.hierarchy.rows().visibleRange();
        for (auto index = range.first; index < range.past; ++index) {
            const auto row = state.hierarchy.visibleRow(index).value();
            auto bounds = translated(row.row.bounds, region);
            if (row.row.key == scene.selection()) draw.fill(bounds, selected);
            bounds.x += 16 * static_cast<double>(row.depth);
            bounds.width -= 16 * static_cast<double>(row.depth);
            if (row.has_children) draw.text({bounds.x, bounds.y, 20, bounds.height}, row.expanded ? L"▾" : L"▸", subdued);
            bounds.x += 20;
            bounds.width -= 20;
            const auto world = scene.world(row.row.key).value();
            draw.text(bounds, row.label, world.visible ? ink : subdued);
        }
    } else if (pane == scene_pane) {
        const auto region = viewportArea(area);
#ifdef GUI_GAME_3D
        if (viewport) {
            draw.fill(region, RGB(17, 24, 35));
            draw.text(line(area, 4), L"D3D12 3D Scene", subdued);
            draw.text({region.x + 8, region.y + 8, region.width - 16, 24}, viewport->status());
            draw.text(line(area, area.height - 29), L"Click to pick · Drag to orbit · Wheel to dolly", subdued);
            return;
        }
#endif
        draw.text(line(area, 4), L"Scene schematic", subdued);
        draw.fill(region, RGB(17, 24, 35));
        {
            const ClipRegion clipped(draw, region);
            const auto center = docking::center(region);
            for (auto x = center.x; x < region.x + region.width; x += 32) draw.fill({x, region.y, 1, region.height}, edge);
            for (auto x = center.x - 32; x >= region.x; x -= 32) draw.fill({x, region.y, 1, region.height}, edge);
            for (auto y = center.y; y < region.y + region.height; y += 32) draw.fill({region.x, y, region.width, 1}, edge);
            for (auto y = center.y - 32; y >= region.y; y -= 32) draw.fill({region.x, y, region.width, 1}, edge);
            for (const auto& marker : sceneMarkers(scene, region)) {
                if (marker.entity == scene.selection()) draw.fill({marker.bounds.x - 3, marker.bounds.y - 3, marker.bounds.width + 6, marker.bounds.height + 6}, accent);
                draw.fill(marker.bounds, tint(marker.tint));
                draw.text({marker.bounds.x - 20, marker.bounds.y + marker.bounds.height + 3, 104, 18}, scene.find(marker.entity)->name);
            }
        }
        draw.text(line(area, area.height - 29), std::to_wstring(scene.entities().size() - 1) + L" entities    ·    rev " + std::to_wstring(scene.revision()), subdued);
    } else if (pane == properties_pane) {
        if (!entity) return;
        draw.text(line(area, 6, 30), entity->name, accent);
        draw.text(line(area, 37), "Kind   " + std::string(title(entity->kind)));
        const auto* parent = scene.find(entity->parent);
        draw.text(line(area, 63), "Parent   " + (parent ? parent->name : std::string("—")));
        const auto* asset = entity->asset ? scene.asset(*entity->asset) : nullptr;
        draw.text(line(area, 89), "Asset   " + (asset ? asset->name : std::string("—")));
        if (entity->id == scene_root) {
            draw.text(line(area, 124), L"Read-only scene root", subdued);
            return;
        }
        draw.text(line(area, 116), L"Local position", subdued);
        constexpr std::array names{L"X", L"Y", L"Z"};
        for (std::size_t axis = 0; axis < names.size(); ++axis) {
            const auto row = propertyAxis(area, axis);
            const auto [minus, plus] = steps(row);
            draw.text({row.x, row.y, std::max(0., minus.x - row.x - 4), row.height}, std::wstring(names[axis]) + L"   " + std::to_wstring(entity->position[axis]));
            draw.button(minus, L"−");
            draw.button(plus, L"+");
        }
        draw.button(visibilityButton(area), entity->enabled ? L"Visible · on" : L"Visible · off");
        draw.button(deleteButton(area), L"Delete subtree");
    } else if (pane == assets_pane) {
        draw.text(line(area, 2), L"Sample assets", subdued);
        draw.button(assetButton(area, false), L"Create child");
        draw.button(assetButton(area, true), L"Assign asset");
        const auto region = assetArea(area);
        resizeAssets(region);
        const ClipRegion clipped(draw, region);
        const auto range = state.asset_rows.visibleRange();
        for (auto index = range.first; index < range.past; ++index) {
            const auto row = state.asset_rows.visibleRow(index).value();
            const auto bounds = translated(row.bounds, region);
            if (row.selected) draw.fill(bounds, selected);
            const auto* asset = scene.asset(static_cast<AssetId>(row.key));
            draw.fill({bounds.x + 4, bounds.y + 5, 14, 14}, tint(asset->tint));
            draw.text({bounds.x + 24, bounds.y, std::max(0., bounds.width - 28), bounds.height}, asset->name);
        }
    } else if (pane == log_pane) {
        const auto& history = scene.console();
        draw.text(line(area, 4), state.status().empty() ? "Scene changes" : state.status(), state.status().empty() ? subdued : RGB(239, 172, 105));
        const auto region = consoleArea(area);
        resizeConsole(region);
        const ClipRegion clipped(draw, region);
        const auto range = state.log_rows.visibleRange();
        for (auto index = range.first; index < range.past; ++index) {
            const auto row = state.log_rows.visibleRow(index).value();
            const auto& entry = history.at(index);
            const auto text = "r" + std::to_string(entry.revision) + "   " + std::string(title(entry.action)) + " " + entry.name;
            draw.text(translated(row.bounds, region), text, entry.revision == scene.revision() ? accent : ink);
        }
    }
}

} // namespace graphics_ui::example::game_editor
