#include <graphics-ui/core/resources.hpp>

#include <iostream>
#include <limits>
#include <thread>

using namespace graphics_ui::core;

namespace {

int fail(const char* name, int line) {
    std::cerr << "FAIL: " << name << " at line " << line << "\n";
    return 1;
}

#define CHECK(...)                                       \
    do {                                                 \
        if (!(__VA_ARGS__)) return fail(#__VA_ARGS__, __LINE__); \
    } while (false)

int testScopeOverrideAndIsolation() {
    auto dict_res = ResourceDictionary::create();
    CHECK(dict_res.has_value());
    auto& dict = **dict_res;

    const auto root = dict.rootScope();
    CHECK(dict.generation() == 0);
    CHECK(!dict.activeTheme().has_value());

    CHECK(dict.setResource(root, "surface.bg", RenderColor{245, 247, 250, 255}).has_value());
    CHECK(dict.setResource(root, "app.title", std::string("GraphicsUI")).has_value());
    CHECK(dict.setResource(root, "ui.font", FontResource{"Inter", 14.0, 500, false}).has_value());
    CHECK(dict.setResource(root, "spacing.md", 12.0).has_value());
    CHECK(dict.generation() == 4);

    auto panel_res = dict.createScope(root);
    CHECK(panel_res.has_value());
    const auto panel = *panel_res;

    auto leaf_res = dict.createScope(panel);
    CHECK(leaf_res.has_value());
    const auto leaf = *leaf_res;

    // 자식 스코프가 부모 값을 상속받는다.
    const auto inherited_bg = dict.resolveColor(leaf, "surface.bg");
    CHECK(inherited_bg.has_value() && *inherited_bg == RenderColor{245, 247, 250, 255});
    const auto inherited_title = dict.resolveText(leaf, "app.title");
    CHECK(inherited_title.has_value() && *inherited_title == "GraphicsUI");
    const auto inherited_font = dict.resolveFont(leaf, "ui.font");
    CHECK(inherited_font.has_value() && inherited_font->family == "Inter" && inherited_font->weight == 500);
    const auto inherited_len = dict.resolveLength(leaf, "spacing.md");
    CHECK(inherited_len.has_value() && *inherited_len == 12.0);

    // 자식 스코프 오버라이드는 부모를 오염시키지 않는다.
    CHECK(dict.setResource(panel, "surface.bg", RenderColor{30, 34, 42, 255}).has_value());
    CHECK(dict.setResource(leaf, "spacing.md", 6.0).has_value());
    CHECK(dict.resolveColor(root, "surface.bg") == RenderColor{245, 247, 250, 255});
    CHECK(dict.resolveColor(panel, "surface.bg") == RenderColor{30, 34, 42, 255});
    CHECK(dict.resolveColor(leaf, "surface.bg") == RenderColor{30, 34, 42, 255});
    CHECK(dict.resolveLength(panel, "spacing.md") == 12.0);
    CHECK(dict.resolveLength(leaf, "spacing.md") == 6.0);

    // 타입 불일치 조회는 invalid_argument를 반환한다.
    CHECK(dict.resolveText(leaf, "surface.bg") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(dict.resolveColor(leaf, "app.title") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(dict.resolveLength(leaf, "ui.font") == std::unexpected(ErrorCode::invalid_argument));

    // 스코프 제거 시 하위 스코프까지 무효화(stale_handle)된다.
    CHECK(dict.removeScope(root) == std::unexpected(ErrorCode::invalid_argument));
    CHECK(dict.removeScope(panel).has_value());
    CHECK(dict.resolveColor(panel, "surface.bg") == std::unexpected(ErrorCode::stale_handle));
    CHECK(dict.resolveLength(leaf, "spacing.md") == std::unexpected(ErrorCode::stale_handle));
    CHECK(dict.resolveColor(root, "surface.bg") == RenderColor{245, 247, 250, 255});

    return 0;
}

int testTypeConstraintsAndAliases() {
    auto dict_res = ResourceDictionary::create();
    CHECK(dict_res.has_value());
    auto& dict = **dict_res;
    const auto root = dict.rootScope();

    CHECK(dict.setKeyTypeConstraint("accent.color", ResourceKind::color).has_value());
    CHECK(dict.setKeyTypeConstraint("accent.alias", ResourceKind::color).has_value());
    CHECK(dict.setKeyTypeConstraint("bad.alias.constraint", ResourceKind::alias) ==
          std::unexpected(ErrorCode::invalid_argument));

    // 타입 제약 위반 거부 및 세대 보존
    const auto gen_before = dict.generation();
    CHECK(dict.setResource(root, "accent.color", std::string("#ff0000")) ==
          std::unexpected(ErrorCode::invalid_argument));
    CHECK(dict.generation() == gen_before);

    CHECK(dict.setResource(root, "accent.color", RenderColor{0, 120, 212, 255}).has_value());
    CHECK(dict.setResource(root, "accent.alias", ResourceAlias{"accent.color"}).has_value());
    CHECK(dict.resolveColor(root, "accent.alias") == RenderColor{0, 120, 212, 255});

    // 자식 스코프에서 별칭 대상을 오버라이드하면 자식에서 별칭 해석 결과도 함께 바뀐다.
    auto child = dict.createScope(root);
    CHECK(child.has_value());
    CHECK(dict.setResource(*child, "accent.color", RenderColor{230, 90, 40, 255}).has_value());
    CHECK(dict.resolveColor(*child, "accent.alias") == RenderColor{230, 90, 40, 255});
    CHECK(dict.resolveColor(root, "accent.alias") == RenderColor{0, 120, 212, 255});

    // 직접 순환(A -> A) 및 간접 순환(A -> B -> A) 검출과 상태/세대 보존
    const auto gen_cycle = dict.generation();
    CHECK(dict.setResource(root, "self.loop", ResourceAlias{"self.loop"}) ==
          std::unexpected(ErrorCode::dependency_cycle));
    CHECK(dict.generation() == gen_cycle);

    CHECK(dict.setResource(root, "alias.a", ResourceAlias{"alias.b"}).has_value());
    const auto gen_ab = dict.generation();
    CHECK(dict.setResource(root, "alias.b", ResourceAlias{"alias.a"}) ==
          std::unexpected(ErrorCode::dependency_cycle));
    CHECK(dict.generation() == gen_ab);

    // 잘못된 값(NaN/빈 글꼴명/잘못된 가중치/빈 키) 거부
    CHECK(dict.setResource(root, "", std::string("x")) == std::unexpected(ErrorCode::invalid_argument));
    CHECK(dict.setResource(root, "bad.len", std::numeric_limits<double>::quiet_NaN()) ==
          std::unexpected(ErrorCode::invalid_argument));
    CHECK(dict.setResource(root, "bad.font", FontResource{"", 14.0, 400, false}) ==
          std::unexpected(ErrorCode::invalid_argument));
    CHECK(dict.setResource(root, "bad.font", FontResource{"Inter", 0.0, 400, false}) ==
          std::unexpected(ErrorCode::invalid_argument));

    return 0;
}

int testThemeSwitchingAndTransactionalRollback() {
    auto dict_res = ResourceDictionary::create();
    CHECK(dict_res.has_value());
    auto& dict = **dict_res;
    const auto root = dict.rootScope();

    CHECK(dict.setKeyTypeConstraint("surface.bg", ResourceKind::color).has_value());
    CHECK(dict.setKeyTypeConstraint("accent.fg", ResourceKind::color).has_value());

    CHECK(dict.setResource(root, "surface.bg", RenderColor{250, 250, 250, 255}).has_value());
    CHECK(dict.setResource(root, "accent.fg", RenderColor{10, 80, 200, 255}).has_value());

    auto local_res = dict.createScope(root);
    CHECK(local_res.has_value());
    const auto local = *local_res;
    CHECK(dict.setResource(local, "accent.fg", RenderColor{200, 30, 90, 255}).has_value());

    ThemeSpec dark;
    dark.name = "dark";
    dark.overrides = {
        {"surface.bg", RenderColor{18, 22, 30, 255}},
        {"accent.fg", RenderColor{90, 180, 255, 255}},
        {"panel.bg", ResourceAlias{"surface.bg"}},
    };
    CHECK(dict.registerTheme(dark).has_value());

    // 타입 제약 위반 테마 등록 후 적용 시 원자적 실패 + 롤백 검증
    ThemeSpec broken_type;
    broken_type.name = "broken-type";
    broken_type.overrides = {
        {"surface.bg", RenderColor{0, 0, 0, 255}},
        {"accent.fg", std::string("not-a-color")},
    };
    CHECK(dict.registerTheme(broken_type).has_value());

    // 순환 별칭 테마 등록 후 적용 시 원자적 실패 + 롤백 검증
    ThemeSpec broken_cycle;
    broken_cycle.name = "broken-cycle";
    broken_cycle.overrides = {
        {"c.one", ResourceAlias{"c.two"}},
        {"c.two", ResourceAlias{"c.one"}},
    };
    CHECK(dict.registerTheme(broken_cycle).has_value());

    // 정상 dark 테마 적용
    const auto gen_before_dark = dict.generation();
    CHECK(dict.applyTheme("dark").has_value());
    CHECK(dict.generation() == gen_before_dark + 1);
    CHECK(dict.activeTheme() == std::optional<std::string>("dark"));
    CHECK(dict.resolveColor(root, "surface.bg") == RenderColor{18, 22, 30, 255});
    CHECK(dict.resolveColor(root, "panel.bg") == RenderColor{18, 22, 30, 255});
    CHECK(dict.resolveColor(root, "accent.fg") == RenderColor{90, 180, 255, 255});
    // 로컬 자식 스코프 오버라이드는 테마보다 우선 유지된다.
    CHECK(dict.resolveColor(local, "accent.fg") == RenderColor{200, 30, 90, 255});
    CHECK(dict.resolveColor(local, "surface.bg") == RenderColor{18, 22, 30, 255});

    // 실패 테마(타입 오류) 적용: 활성 테마, 세대, 기존 값이 전혀 변경되지 않아야 한다.
    const auto gen_dark = dict.generation();
    CHECK(dict.applyTheme("broken-type") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(dict.generation() == gen_dark);
    CHECK(dict.activeTheme() == std::optional<std::string>("dark"));
    CHECK(dict.resolveColor(root, "surface.bg") == RenderColor{18, 22, 30, 255});
    CHECK(dict.resolveColor(root, "accent.fg") == RenderColor{90, 180, 255, 255});

    // 실패 테마(별칭 순환) 적용: 활성 테마, 세대, 기존 값이 전혀 변경되지 않아야 한다.
    CHECK(dict.applyTheme("broken-cycle") == std::unexpected(ErrorCode::dependency_cycle));
    CHECK(dict.generation() == gen_dark);
    CHECK(dict.activeTheme() == std::optional<std::string>("dark"));

    // 명시적 롤백: dark 적용 직전(테마 없음 / 루트 기본값) 상태로 복원된다.
    CHECK(dict.rollbackTheme().has_value());
    CHECK(dict.generation() == gen_dark + 1);
    CHECK(!dict.activeTheme().has_value());
    CHECK(dict.resolveColor(root, "surface.bg") == RenderColor{250, 250, 250, 255});
    CHECK(dict.resolveColor(root, "accent.fg") == RenderColor{10, 80, 200, 255});
    CHECK(dict.rollbackTheme() == std::unexpected(ErrorCode::invalid_argument));

    return 0;
}

int testTemplateRegistryOverrideAndCycleDetection() {
    auto reg_res = TemplateRegistry::create();
    CHECK(reg_res.has_value());
    auto& reg = **reg_res;
    const auto root = reg.rootScope();

    CHECK(reg.registerTemplate(root, ControlTemplate{
        "Badge", "TextBlock", "Panel", {}, {{"padding", "4px"}}
    }).has_value());
    CHECK(reg.registerTemplate(root, ControlTemplate{
        "HeaderCard", "Panel", "StackPanel", {"Badge"}, {{"gap", "8px"}}
    }).has_value());
    CHECK(reg.validateDependencies(root, "HeaderCard").has_value());

    // 자식 스코프에서 Badge 템플릿 오버라이드
    auto dialog_res = reg.createScope(root);
    CHECK(dialog_res.has_value());
    const auto dialog = *dialog_res;
    CHECK(reg.registerTemplate(dialog, ControlTemplate{
        "Badge", "TextBlock", "FlexPanel", {}, {{"padding", "8px"}}
    }).has_value());

    const auto root_badge = reg.resolveTemplate(root, "Badge");
    const auto dialog_badge = reg.resolveTemplate(dialog, "Badge");
    CHECK(root_badge.has_value() && root_badge->root_element == "Panel");
    CHECK(dialog_badge.has_value() && dialog_badge->root_element == "FlexPanel");

    // 순환 의존성 거부(Badge -> HeaderCard -> Badge) 및 세대 보존
    const auto gen_before_cycle = reg.generation();
    CHECK(reg.registerTemplate(dialog, ControlTemplate{
        "Badge", "TextBlock", "FlexPanel", {"HeaderCard"}, {}
    }) == std::unexpected(ErrorCode::dependency_cycle));
    CHECK(reg.generation() == gen_before_cycle);
    CHECK(reg.resolveTemplate(dialog, "Badge")->root_element == "FlexPanel");

    // 미존재 의존성은 validateDependencies에서 거부된다.
    CHECK(reg.registerTemplate(root, ControlTemplate{
        "BrokenCard", "Panel", "Panel", {"MissingSubTemplate"}, {}
    }).has_value());
    CHECK(reg.validateDependencies(root, "BrokenCard") == std::unexpected(ErrorCode::invalid_argument));

    // 스코프 제거 후 stale_handle 반환
    CHECK(reg.removeScope(dialog).has_value());
    CHECK(reg.resolveTemplate(dialog, "Badge") == std::unexpected(ErrorCode::stale_handle));

    return 0;
}

int testOwnerThreadEnforcement() {
    auto dict_res = ResourceDictionary::create();
    auto reg_res = TemplateRegistry::create();
    CHECK(dict_res.has_value() && reg_res.has_value());

    ErrorCode dict_err = ErrorCode::invalid_argument;
    ErrorCode reg_err = ErrorCode::invalid_argument;
    std::thread worker([&]() {
        const auto d = (*dict_res)->setResource((*dict_res)->rootScope(), "k", std::string("v"));
        if (!d) dict_err = d.error();
        const auto r = (*reg_res)->resolveTemplate((*reg_res)->rootScope(), "x");
        if (!r) reg_err = r.error();
    });
    worker.join();
    CHECK(dict_err == ErrorCode::wrong_thread);
    CHECK(reg_err == ErrorCode::wrong_thread);
    return 0;
}

} // namespace

int main() {
    if (testScopeOverrideAndIsolation() != 0) return 1;
    if (testTypeConstraintsAndAliases() != 0) return 1;
    if (testThemeSwitchingAndTransactionalRollback() != 0) return 1;
    if (testTemplateRegistryOverrideAndCycleDetection() != 0) return 1;
    if (testOwnerThreadEnforcement() != 0) return 1;
    std::cout << "core_resources_contracts: PASS\n";
    return 0;
}
