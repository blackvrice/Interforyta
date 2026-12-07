#include <graphics-ui/core/docking.hpp>

#include "../src/core/sha256.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

using namespace graphics_ui::core;

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void seal(std::vector<std::byte>& bytes) {
    auto payload = std::span(bytes).first(bytes.size() - 32);
    const auto hash = detail::sha256(payload);
    std::ranges::copy(hash, bytes.end() - 32);
}

void overwrite(std::vector<std::byte>& bytes, std::size_t offset, DockPaneId id) {
    for (std::size_t byte = 0; byte < 4; ++byte)
        bytes[offset + byte] = static_cast<std::byte>((id >> (byte * 8)) & 0xff);
    seal(bytes);
}

void testCatalogAndArchive() {
    require(DockLayout::create({}) == std::unexpected(ErrorCode::invalid_argument), "Empty catalog accepted");
    require(DockLayout::create(std::array<DockPaneId, 2>{4, 4}) == std::unexpected(ErrorCode::invalid_argument), "Duplicate catalog accepted");
    require(DockLayout::create(std::array<DockPaneId, 2>{0, 4}) == std::unexpected(ErrorCode::invalid_argument), "Zero catalog key accepted");
    require(DockLayout::create(std::array<DockPaneId, 129>{}) == std::unexpected(ErrorCode::limit_exceeded), "Catalog limit missed");
    auto layout = std::move(DockLayout::create(std::array<DockPaneId, 3>{10, 4, 8}).value());
    const auto saved = layout->save().value();
    require(layout->arrange({320, 200})->tabs.front().pane == 10, "Host tab order was sorted");
    require(layout->dock(99, 4, DockSide::left) == std::unexpected(ErrorCode::invalid_argument), "Unknown pane accepted");
    require(layout->dock(8, 0, DockSide::tab_after) == std::unexpected(ErrorCode::invalid_argument), "Empty target accepted for a populated root");
    require(layout->undock(8, {1, 2, 0, 10}) == std::unexpected(ErrorCode::invalid_argument), "Invalid native bounds accepted");
    require(layout->moveFloating(8, {1, 2, 10, 10}) == std::unexpected(ErrorCode::invalid_argument), "Moved a docked pane as a window");
    auto damaged = saved;
    damaged.back() ^= std::byte{1};
    require(layout->restore(damaged) == std::unexpected(ErrorCode::invalid_argument), "Corrupt checksum accepted");
    require(layout->restore(std::span(saved).first(saved.size() - 1)) == std::unexpected(ErrorCode::invalid_argument), "Truncated bytes accepted");
    auto illegal_focus = saved;
    overwrite(illegal_focus, illegal_focus.size() - 36, 4);
    require(layout->restore(illegal_focus) == std::unexpected(ErrorCode::invalid_argument), "Inactive focused tab accepted");
    auto duplicate_tab = saved;
    overwrite(duplicate_tab, 8 + 1 + 2 + 4 + 4, 10);
    require(layout->restore(duplicate_tab) == std::unexpected(ErrorCode::invalid_argument), "Duplicate persisted pane accepted");
    auto unknown_tab = saved;
    overwrite(unknown_tab, 8 + 1 + 2 + 4 + 4, 17);
    require(layout->restore(unknown_tab) == std::unexpected(ErrorCode::invalid_argument), "Unknown persisted pane accepted");
    require(layout->restore(std::vector<std::byte>(dock_layout_byte_limit + 1)) ==
        std::unexpected(ErrorCode::limit_exceeded), "Archive limit missed");
    require(layout->save() == saved, "Rejected operation replaced persistent state");
}

void testGeometryAndIdentity() {
    constexpr std::array<DockPaneId, 4> ids{10, 20, 30, 40};
    auto layout = std::move(DockLayout::create(ids).value());
    auto other = std::move(DockLayout::create(ids).value());
    require(layout->dock(10, 40, DockSide::left).has_value(), "Horizontal split failed");
    require(layout->dock(20, 40, DockSide::top).has_value(), "Vertical split failed");
    const auto frame = layout->arrange({640, 380}).value();
    require(frame.groups.size() == 3 && frame.dividers.size() == 2, "Unexpected Dock shape");
    require(other->resize(frame.dividers[0].key, .3) == std::unexpected(ErrorCode::stale_handle), "Foreign divider key accepted");
    require(layout->resize(frame.dividers[0].key, std::numeric_limits<double>::infinity()) ==
        std::unexpected(ErrorCode::invalid_argument), "Infinite ratio accepted");
    require(layout->resize(frame.dividers[0].key, .01).has_value(), "Resize failed");
    require(layout->resize(frame.dividers[0].key, .2) == std::unexpected(ErrorCode::stale_handle), "Old divider key accepted");
    const auto clamped = layout->arrange({640, 380}).value();
    require(clamped.groups.front().bounds.width == 72, "Minimum group width was not enforced");
    for (const auto size : {LayoutSize{0, 0}, LayoutSize{13, 8}, LayoutSize{1.25, 3.5}}) {
        const auto squeezed = layout->arrange(size).value();
        for (const auto& group : squeezed.groups) {
            const auto& box = group.bounds;
            require(box.width >= 0 && box.height >= 0 && box.x + box.width <= size.width + 1e-9 &&
                box.y + box.height <= size.height + 1e-9, "Tiny workspace produced out-of-bounds geometry");
        }
    }
    require(!layout->arrange({-1, 2}), "Invalid viewport accepted");
    Result<void> wrong;
    std::thread worker([&] { wrong = layout->select(10); });
    worker.join();
    require(wrong == std::unexpected(ErrorCode::wrong_thread), "Non-owner thread mutated the layout");
}

void testCollapseAndBounds() {
    auto layout = std::move(DockLayout::create(std::array<DockPaneId, 2>{1, 2}).value());
    require(layout->dock(1, 2, DockSide::right).has_value(), "Set up collapse");
    require(layout->undock(2, {-41, 73, 320, 220}).has_value(), "Float first group");
    const auto lone = layout->arrange({120, 70}).value();
    require(lone.groups.size() == 1 && lone.dividers.empty() && lone.focused == 2, "Empty group did not collapse");
    require(layout->undock(1, {25, 13, 112, 90}).has_value(), "Float remaining group");
    require(layout->moveFloating(2, {-81, 15, 322, 231}).has_value(), "Move floating rectangle");
    const auto floated = layout->arrange({400, 240}).value();
    require(floated.groups.empty() && floated.focused == 1 &&
        floated.floating[0].bounds == DockFloatingBounds{-81, 15, 322, 231}, "Window placement stole focus");
    const auto saved = layout->save().value();
    auto restored = std::move(DockLayout::create(std::array<DockPaneId, 2>{2, 1}).value());
    require(restored->restore(saved).has_value() && restored->save() == saved, "Empty main layout did not round trip");
    require(restored->dock(1, 0, DockSide::tab_after).has_value() && restored->arrange({4, 4})->groups.size() == 1,
            "Redock into an empty main layout failed");
    require(restored->dock(2, 1, DockSide::tab_before).has_value() && restored->arrange({4, 4})->tabs.front().pane == 2,
            "Tab order was lost when redocking");
}

void testDepthLimit() {
    std::array<DockPaneId, 40> ids{};
    for (std::size_t index = 0; index < ids.size(); ++index) ids[index] = static_cast<DockPaneId>(index + 1);
    auto layout = std::move(DockLayout::create(ids).value());
    for (DockPaneId pane = 1; pane < 32; ++pane)
        require(layout->dock(pane, 40, DockSide::left).has_value(), "Rejected a supported nested Dock layout");
    const auto syntax = layout->save().value();
    require(layout->dock(32, 40, DockSide::left) == std::unexpected(ErrorCode::limit_exceeded), "Depth limit not enforced");
    require(layout->save() == syntax, "Depth rejection displaced panes");
}

void testAutoHideCrossDragAndWindowThemeDpi() {
    auto layout = std::move(DockLayout::create(std::array<DockPaneId, 4>{101, 102, 103, 104}).value());

    // 1) Auto-Hide 등록/확장/접기/해제 및 부정 입력 검증.
    require(layout->setAutoHide(103, DockAutoHideEdge::bottom).has_value(), "Set auto-hide on docked pane");
    require(layout->setAutoHide(104, DockAutoHideEdge::right).has_value(), "Set second auto-hide pane");
    require(!layout->setAutoHide(999, DockAutoHideEdge::left), "Unknown pane auto-hide rejected");
    require(layout->expandAutoHide(103).has_value(), "Expand auto-hide pane 103");
    auto ah = layout->autoHidePanes().value();
    require(ah.size() == 2 && ah[0].pane == 103 && ah[0].expanded && !ah[1].expanded,
            "Single expanded auto-hide invariant");
    require(layout->expandAutoHide(104).has_value(), "Switch expanded auto-hide to 104");
    ah = layout->autoHidePanes().value();
    require(!ah[0].expanded && ah[1].expanded, "Expanding another auto-hide collapses previous");
    require(layout->collapseAutoHide().has_value(), "Collapse auto-hide");
    ah = layout->autoHidePanes().value();
    require(!ah[0].expanded && !ah[1].expanded, "All auto-hide collapsed");

    // 2) 교차 창 드래그 세션 (분리 -> 취소 -> 재도킹).
    const auto drag1 = layout->beginDrag(102);
    require(drag1.has_value() && drag1->active && drag1->pane == 102, "Begin drag pane 102");
    require(layout->beginDrag(103) == std::unexpected(ErrorCode::busy), "Concurrent drag rejected");
    require(layout->completeDragToFloating({100, 120, 420, 320}).has_value(), "Complete drag to floating");
    require(!layout->dragSession().value().active, "Drag session cleared after floating");
    // 플로팅 상태 패널에는 Auto-Hide 불가.
    require(!layout->setAutoHide(102, DockAutoHideEdge::left), "Floating pane auto-hide rejected");
    // 드래그 취소 시 레이아웃/리비전 불변.
    const auto before_cancel = layout->arrange({800, 600}).value().revision;
    require(layout->beginDrag(102).has_value(), "Begin redock drag");
    require(layout->cancelDrag().has_value(), "Cancel drag");
    require(layout->arrange({800, 600}).value().revision == before_cancel, "Cancel drag kept revision");
    // 실제 교차 창 재도킹.
    require(layout->beginDrag(102).has_value(), "Begin redock drag 2");
    require(layout->completeDragToDock(101, DockSide::right).has_value(), "Complete drag to dock");
    require(layout->arrange({800, 600}).value().floating.empty(), "Floating cleared after redock");

    // 3) 창별 테마 오버라이드 및 멀티 모니터 DPI 스케일 검증.
    require(layout->setWindowThemeOverride(0, "fluent2.dark").has_value(), "Set main window theme");
    require(layout->setWindowThemeOverride(102, "macos.glass.light").has_value(), "Set floating window theme");
    require(layout->effectiveWindowTheme(0, "graphics.modern.light").value() == "fluent2.dark", "Main override active");
    require(layout->effectiveWindowTheme(102, "graphics.modern.light").value() == "macos.glass.light", "Pane override active");
    require(layout->effectiveWindowTheme(103, "graphics.modern.light").value() == "graphics.modern.light", "Unset pane inherits global");
    require(layout->setWindowThemeOverride(102, "").has_value(), "Clear pane override");
    require(layout->effectiveWindowTheme(102, "graphics.modern.light").value() == "graphics.modern.light", "Cleared override falls back");

    require(layout->setWindowDpiScale(0, 1.0).has_value(), "Set main DPI 1.0");
    require(layout->setWindowDpiScale(102, 1.5).has_value(), "Set pane 102 DPI 1.5");
    require(layout->setWindowDpiScale(103, 2.0).has_value(), "Set pane 103 DPI 2.0");
    require(!layout->setWindowDpiScale(103, 0.0), "Zero DPI rejected");
    require(!layout->setWindowDpiScale(103, 5.0), "Out-of-range DPI rejected");
    require(layout->windowDpiScale(102).value() == 1.5 && layout->windowDpiScale(104).value() == 1.0,
            "DPI scale query matches");
}
} // namespace

int main() try {
    testCatalogAndArchive();
    testGeometryAndIdentity();
    testCollapseAndBounds();
    testDepthLimit();
    testAutoHideCrossDragAndWindowThemeDpi();
    std::cout << "{\"core_docking\":\"passed\",\"groups\":5,\"archive_boundaries\":true,\"thread_affinity\":true,\"auto_hide\":true,\"cross_window_drag\":true,\"per_window_theme_dpi\":true}\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
