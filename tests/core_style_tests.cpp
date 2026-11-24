#include <graphics-ui/core/style.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace graphics_ui::core;

constexpr RenderColor red{210, 24, 32};
constexpr RenderColor green{19, 130, 68};
constexpr RenderColor blue{22, 78, 190};
constexpr RenderColor white{255, 255, 255};

void check(bool passed, const char* message) {
    if (!passed) throw std::runtime_error(message);
}

ThemeDefinition theme() {
    ThemeDefinition sheet{{{"accent", red}, {"gap.compact", 4.0}, {"gap.regular", 12.0},
                           {"body", StyleFont{7, 14}}, {"panel", LayoutInsets{1, 2, 3, 4}}}, {}};
    StylePatch common;
    common.fill = StyleTokenRef<RenderColor>{"accent"};
    common.padding = StyleTokenRef<LayoutInsets>{"panel"};
    common.font = StyleTokenRef<StyleFont>{"body"};
    StylePatch regular;
    regular.gap = StyleTokenRef<double>{"gap.regular"};
    StylePatch compact;
    compact.gap = StyleTokenRef<double>{"gap.compact"};
    StylePatch emphasis;
    emphasis.fill = green;
    StylePatch disabled;
    disabled.fill = blue;
    // Cross-layer precedence is independent of where the rule was declared.
    sheet.rules = {{StyleLayer::state, "disabled", {}, disabled},
        {StyleLayer::class_name, "accent", {}, emphasis}, {StyleLayer::role, "card", {}, common},
        {StyleLayer::role, "card", {0, 420}, compact}, {StyleLayer::role, "card", {420, {}}, regular}};
    return sheet;
}

void precedenceBreakpointsAndInvalidation() {
    auto tree = ComponentTree::create().value();
    const std::array<ComponentSpec, 4> components{{{std::nullopt, 1, 0}, {0, 2, 1}, {0, 2, 2}, {0, 2, 3}}};
    check(tree->commit(components) == 1, "Style fixture could not mount");
    const auto mounted = tree->snapshot().value();
    const auto root = mounted.components[0].handle;
    const auto role_card = mounted.components[1].handle;
    const auto class_card = mounted.components[2].handle;
    const auto state_card = mounted.components[3].handle;
    std::array nodes{StyleNode{state_card, "card", "accent", "disabled", {}, {}},
                     StyleNode{root, {}, {}, {}, {}, {}},
                     StyleNode{class_card, "card", "accent", {}, {}, {}},
                     StyleNode{role_card, "card", {}, {}, {}, {}}};
    StyleEngine engine;
    auto sheet = theme();
    check(engine.reload(sheet, mounted, nodes, 419.5).has_value(), "Valid theme failed to publish");
    const auto node = [&](ComponentHandle handle) -> const ResolvedStyleNode& { return *engine.frame().find(handle); };
    check(node(role_card).properties.fill == red && node(class_card).properties.fill == green &&
          node(state_card).properties.fill == blue && node(role_card).properties.gap == 4 &&
          node(role_card).properties.padding == LayoutInsets{1, 2, 3, 4} &&
          node(role_card).properties.font == StyleFont{7, 14} && engine.frame().themeRevision() == 1 &&
          engine.frame().treeRevision() == mounted.revision && engine.frame().changed() == StyleChange{true, true},
          "Token resolution, responsive rule or precedence did not match");

    nodes[0].overrides.fill = white;
    check(engine.update(mounted, nodes, 419.5).has_value() && node(state_card).properties.fill == white &&
          node(state_card).changed == StyleChange{false, true} && node(role_card).changed == StyleChange{} &&
          engine.frame().changed() == StyleChange{false, true}, "Instance paint override triggered wrong invalidation");
    check(engine.update(mounted, nodes, 420).has_value() && node(role_card).properties.gap == 12 &&
          node(root).changed == StyleChange{} && node(state_card).changed == StyleChange{true, false} &&
          engine.frame().changed() == StyleChange{true, false}, "Exact width boundary did not invalidate layout only");

    // Mutating the source after publication does not mutate the active theme.
    sheet.tokens.front().value = white;
    check(engine.update(mounted, nodes, 420).has_value() && node(role_card).properties.fill == red &&
          engine.frame().changed() == StyleChange{}, "Engine borrowed a mutable theme input");
    check(engine.reload(sheet, mounted, nodes, 420).has_value() && node(role_card).properties.fill == white &&
          node(role_card).changed == StyleChange{false, true} && node(class_card).changed == StyleChange{} &&
          node(state_card).changed == StyleChange{} && engine.frame().themeRevision() == 2,
          "Palette reload ignored resolved overrides or invalidated layout");
    sheet.tokens[2].value = 15.0;
    check(engine.reload(sheet, mounted, nodes, 440).has_value() && node(role_card).properties.gap == 15 &&
          engine.frame().changed() == StyleChange{true, false} && node(root).changed == StyleChange{},
          "Spacing reload did not invalidate layout independently of paint");
    sheet.tokens[3].value = StyleFont{7, 17};
    check(engine.reload(sheet, mounted, nodes, 420).has_value() && node(role_card).properties.font == StyleFont{7, 17} &&
          engine.frame().changed() == StyleChange{true, true} && node(root).changed == StyleChange{},
          "Font reload did not invalidate both layout and paint");
}

void rollbackAndComponentIdentity() {
    auto tree = ComponentTree::create().value();
    std::array<ComponentSpec, 2> components{{{std::nullopt, 1, 0}, {0, 2, 1}}};
    check(tree->commit(components) == 1, "Rollback fixture could not mount");
    auto mounted = tree->snapshot().value();
    const auto card = mounted.components[1].handle;
    std::array nodes{StyleNode{card, "card", {}, {}, {}, {}}};
    StyleEngine engine;
    auto sheet = theme();
    check(engine.reload(sheet, mounted, nodes, 400).has_value(), "Initial theme reload failed");
    const auto* committed = engine.frame().find(card);
    auto rejected = [&](const StyleResult<void>& result, StyleErrorCode code) -> const StyleError& {
        check(!result && result.error().code == code && engine.frame().themeRevision() == 1 &&
              engine.frame().find(card) == committed && committed->properties.fill == red,
              "Rejected style update changed the published frame");
        return result.error();
    };
    auto invalid = sheet;
    invalid.rules.back().patch.gap = StyleTokenRef<double>{"missing"};
    const auto inactive = engine.reload(invalid, mounted, nodes, 400);
    const auto& missing = rejected(inactive, StyleErrorCode::unknown_token);
    check(missing.name == "missing" && missing.rule_index == 4, "Invalid inactive rule lost its location");
    invalid.rules.back().patch.gap = StyleTokenRef<double>{"accent"};
    rejected(engine.reload(invalid, mounted, nodes, 400), StyleErrorCode::token_type_mismatch);
    invalid = sheet;
    invalid.tokens.push_back(invalid.tokens.front());
    rejected(engine.reload(invalid, mounted, nodes, 400), StyleErrorCode::duplicate_token);
    invalid = sheet;
    invalid.rules.push_back(invalid.rules.front());
    rejected(engine.reload(invalid, mounted, nodes, 400), StyleErrorCode::duplicate_rule);
    invalid = sheet;
    invalid.tokens[3].value = StyleFont{7, 0};
    rejected(engine.reload(invalid, mounted, nodes, 400), StyleErrorCode::invalid_value);
    rejected(engine.update(mounted, nodes, std::numeric_limits<double>::infinity()), StyleErrorCode::invalid_width);

    auto with_override = nodes;
    with_override[0].overrides.fill = StyleTokenRef<RenderColor>{"instance.fill"};
    invalid = sheet;
    invalid.tokens.front().value = white;
    const auto bad_override = engine.reload(invalid, mounted, with_override, 400);
    const auto& override_error = rejected(bad_override, StyleErrorCode::unknown_token);
    check(override_error.component == card && override_error.name == "instance.fill" && !override_error.rule_index,
          "Invalid override did not identify its component");
    rejected(engine.update(mounted, std::array{nodes[0], nodes[0]}, 400), StyleErrorCode::duplicate_component);
    auto other = ComponentTree::create().value();
    check(other->commit(components) == 1, "Foreign tree could not mount");
    rejected(engine.update(other->snapshot().value(), nodes, 400), StyleErrorCode::invalid_component);

    components[1].visible = false;
    check(tree->commit(components) == 2, "Card could not become hidden");
    mounted = tree->snapshot().value();
    check(engine.update(mounted, nodes, 400).has_value() && !engine.frame().find(card) &&
          engine.frame().changed() == StyleChange{true, true}, "Hidden card remained in the resolved style frame");
    components[1].visible = true;
    check(tree->commit(components) == 3, "Card could not become visible");
    check(engine.update(tree->snapshot().value(), nodes, 400).has_value() &&
          engine.frame().find(card)->changed == StyleChange{true, true}, "Restored card missed initial invalidation");
}
} // namespace

int main() {
    try {
        precedenceBreakpointsAndInvalidation();
        rollbackAndComponentIdentity();
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
