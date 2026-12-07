// 09. DataGrid / Large Table (100,000행 가상화·편집·Undo/Redo·CSV)
#include <graphics-ui/core/specialized_controls.hpp>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    TableEditorModel table;
    if (!table.resize(100000, 12)) return 1;
    if (!table.setCell({0, 0}, "OrderID") || !table.setCell({99999, 11}, "DONE")) return 2;
    if (!table.undo() || !table.redo()) return 3;
    const auto [r0, r1] = table.visibleRowRange(12000.0, 480.0, 24.0);
    if (r1 <= r0) return 4;
    std::cout << "EX09_DATAGRID_PASS rows=" << table.rowCount() << " visible=[" << r0 << "," << r1 << ")\n";
    return 0;
}
