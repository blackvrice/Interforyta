#include <graphics-ui/core/property_grid.hpp>

#include <array>
#include <iostream>
#include <limits>
#include <vector>

using namespace graphics_ui::core;

namespace {

int g_failures = 0;

void check(bool condition, const char* expr, int line) {
    if (!condition) {
        std::cerr << "FAIL line " << line << ": " << expr << '\n';
        ++g_failures;
    }
}

#define CHECK(...) check(static_cast<bool>(__VA_ARGS__), #__VA_ARGS__, __LINE__)

void testSchemaValidationMixedValuesAndAtomicUndo() {
    const std::array<PropertySchema, 5> schema{{
        {"name", "Name", "General", PropertyValueKind::text, false, std::nullopt, std::nullopt, 32,
         [](const PropertyValue& v) -> Result<void> {
             if (std::get<std::string>(v).empty()) return std::unexpected(ErrorCode::invalid_argument);
             return {};
         }},
        {"visible", "Visible", "General", PropertyValueKind::boolean, false, std::nullopt, std::nullopt, std::nullopt, {}},
        {"width", "Width", "Layout", PropertyValueKind::floating, false, 0.0, 4096.0, std::nullopt, {}},
        {"z_order", "Z-Order", "Layout", PropertyValueKind::integer, false, -100.0, 100.0, std::nullopt, {}},
        {"id_tag", "ID Tag", "System", PropertyValueKind::text, true, std::nullopt, std::nullopt, std::nullopt, {}},
    }};

    auto grid = PropertyGridModel::create(schema, PropertyGridOptions{4});
    CHECK(grid.has_value());

    // 2개 객체 등록 (width/name은 다르고 visible/z_order는 동일)
    CHECK((*grid)->upsertTarget({1, {
        {"name", std::string("PanelA")},
        {"visible", true},
        {"width", 320.0},
        {"z_order", std::int64_t{1}},
        {"id_tag", std::string("node_1")},
    }}).has_value());
    CHECK((*grid)->upsertTarget({2, {
        {"name", std::string("PanelB")},
        {"visible", true},
        {"width", 480.0},
        {"z_order", std::int64_t{1}},
        {"id_tag", std::string("node_2")},
    }}).has_value());

    // 다중 선택 및 mixed value 검증
    CHECK((*grid)->setSelectedTargets(std::array<PropertyTargetId, 2>{1, 2}).has_value());
    const auto all_rows = (*grid)->rows();
    CHECK(all_rows.has_value() && all_rows->size() == 5);
    CHECK((*all_rows)[0].mixed && !(*all_rows)[0].common_value.has_value()); // name: PanelA vs PanelB
    CHECK(!(*all_rows)[1].mixed && *(*all_rows)[1].common_value == PropertyValue{true}); // visible
    CHECK((*all_rows)[2].mixed && !(*all_rows)[2].common_value.has_value()); // width: 320 vs 480
    CHECK(!(*all_rows)[3].mixed && *(*all_rows)[3].common_value == PropertyValue{std::int64_t{1}});

    // 카테고리/이름 필터 검증
    const auto layout_rows = (*grid)->rows("layout");
    CHECK(layout_rows.has_value() && layout_rows->size() == 2);

    // 1) 잘못된 쓰기 거부 -> 이전 상태 완벽 보존
    // read-only 속성 쓰기 거부
    CHECK((*grid)->applyWrite(0, {"id_tag", std::string("hacked")}) == std::unexpected(ErrorCode::invalid_argument));
    // 타입 불일치 거부
    CHECK((*grid)->applyWrite(0, {"width", std::int64_t{100}}) == std::unexpected(ErrorCode::invalid_argument));
    // 범위 초과 / NaN 거부
    CHECK((*grid)->applyWrite(0, {"width", -5.0}) == std::unexpected(ErrorCode::invalid_argument));
    CHECK((*grid)->applyWrite(0, {"width", std::numeric_limits<double>::quiet_NaN()}) == std::unexpected(ErrorCode::invalid_argument));
    // 커스텀 validator 거부 (빈 이름)
    CHECK((*grid)->applyWrite(0, {"name", std::string("")}) == std::unexpected(ErrorCode::invalid_argument));
    // stale revision 거부
    CHECK((*grid)->applyWrite(99, {"visible", false}) == std::unexpected(ErrorCode::stale_handle));
    CHECK((*grid)->revision() == 0);

    // 2) 다중 쓰기 중 두 번째 항목이 실패하면 첫 번째 항목도 적용되지 않음(원자적 롤백)
    const std::array<PropertyWrite, 2> partial_bad{{
        {"visible", false},
        {"z_order", std::int64_t{999}}, // max 100 초과
    }};
    CHECK((*grid)->applyWrites(0, partial_bad) == std::unexpected(ErrorCode::invalid_argument));
    CHECK((*grid)->revision() == 0);
    CHECK((*grid)->readTargetProperty(1, "visible") == PropertyValue{true});
    CHECK((*grid)->readTargetProperty(2, "visible") == PropertyValue{true});

    // 3) 유효한 다중 쓰기 원자 커밋 (두 객체의 mixed width를 640.0으로 통일 + visible=false)
    const std::array<PropertyWrite, 2> valid_batch{{
        {"width", 640.0},
        {"visible", false},
    }};
    const auto rev1 = (*grid)->applyWrites(0, valid_batch);
    CHECK(rev1.has_value() && *rev1 == 1);
    CHECK((*grid)->readTargetProperty(1, "width") == PropertyValue{640.0});
    CHECK((*grid)->readTargetProperty(2, "width") == PropertyValue{640.0});
    CHECK((*grid)->readTargetProperty(1, "visible") == PropertyValue{false});
    CHECK((*grid)->readTargetProperty(2, "visible") == PropertyValue{false});
    const auto unified_rows = (*grid)->rows("width");
    CHECK(unified_rows.has_value() && unified_rows->size() == 1 && !unified_rows->front().mixed);

    // 4) 단일 Undo로 두 객체의 기존 개별 mixed 값(320.0 / 480.0)과 visible=true 정확 복원!
    CHECK((*grid)->undo(0) == std::unexpected(ErrorCode::stale_handle));
    const auto rev2 = (*grid)->undo(1);
    CHECK(rev2.has_value() && *rev2 == 2);
    CHECK((*grid)->readTargetProperty(1, "width") == PropertyValue{320.0});
    CHECK((*grid)->readTargetProperty(2, "width") == PropertyValue{480.0});
    CHECK((*grid)->readTargetProperty(1, "visible") == PropertyValue{true});
    CHECK((*grid)->readTargetProperty(2, "visible") == PropertyValue{true});
    const auto restored_rows = (*grid)->rows("width");
    CHECK(restored_rows.has_value() && restored_rows->front().mixed);

    // 5) Redo 복원
    const auto rev3 = (*grid)->redo(2);
    CHECK(rev3.has_value() && *rev3 == 3);
    CHECK((*grid)->readTargetProperty(1, "width") == PropertyValue{640.0});
    CHECK((*grid)->readTargetProperty(2, "width") == PropertyValue{640.0});

    // 6) max_undo_entries=4 상한 축출 검증
    std::uint64_t r = *rev3;
    for (int i = 0; i < 6; ++i) {
        auto nr = (*grid)->applyWrite(r, {"z_order", std::int64_t{i + 10}});
        CHECK(nr.has_value());
        r = *nr;
    }
    CHECK((*grid)->undoCount() == 4);
}

} // namespace

int main() {
    testSchemaValidationMixedValuesAndAtomicUndo();

    if (g_failures != 0) {
        std::cerr << "Total failures: " << g_failures << '\n';
        return 1;
    }
    std::cout << "core_property_grid_contracts: PASS\n";
    return 0;
}
