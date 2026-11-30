#include <graphics-ui/core/document.hpp>

#include <array>
#include <cmath>
#include <iostream>
#include <limits>

using namespace graphics_ui::core;

namespace {

int fail(const char* expr, int line) {
    std::cerr << "FAIL: " << expr << " at line " << line << "\n";
    return 1;
}

#define CHECK(...)                                             \
    do {                                                       \
        if (!(__VA_ARGS__)) return fail(#__VA_ARGS__, __LINE__); \
    } while (false)

bool near(double a, double b) noexcept { return std::abs(a - b) < 1e-6; }

int testResponsiveBreakpointsAndAnchor() {
    Document doc;
    auto& root = doc.nodes.emplace_back();
    root.id = "root";
    root.type = DocumentKind::window;

    // 1) 반응형 StackPanel
    auto& stack = doc.nodes.emplace_back();
    stack.id = "nav-stack";
    stack.parent = 0;
    stack.type = DocumentKind::stack_panel;
    stack.horizontal = false;

    auto& s1 = doc.nodes.emplace_back();
    s1.id = "s1";
    s1.parent = 1;
    s1.type = DocumentKind::text_block;
    s1.text = "Nav1";
    s1.style.width = 100.0;
    s1.style.height = 24.0;

    auto& s2 = doc.nodes.emplace_back();
    s2.id = "s2";
    s2.parent = 1;
    s2.type = DocumentKind::text_block;
    s2.text = "Nav2";
    s2.style.width = 100.0;
    s2.style.height = 24.0;

    // 2) 반응형 Grid
    auto& grid = doc.nodes.emplace_back();
    grid.id = "cards-grid";
    grid.parent = 0;
    grid.type = DocumentKind::grid;
    grid.columns = 1;

    auto& g1 = doc.nodes.emplace_back();
    g1.id = "g1";
    g1.parent = 4;
    g1.type = DocumentKind::text_block;
    g1.text = "Card1";
    g1.style.width = 120.0;
    g1.style.height = 40.0;

    auto& g2 = doc.nodes.emplace_back();
    g2.id = "g2";
    g2.parent = 4;
    g2.type = DocumentKind::text_block;
    g2.text = "Card2";
    g2.style.width = 120.0;
    g2.style.height = 40.0;

    // 3) Anchor 컨테이너
    auto& anchor_host = doc.nodes.emplace_back();
    anchor_host.id = "anchor-host";
    anchor_host.parent = 0;
    anchor_host.type = DocumentKind::panel;
    anchor_host.style.width = 400.0;
    anchor_host.style.height = 200.0;
    anchor_host.style.padding = LayoutInsets{10.0, 10.0, 10.0, 10.0};

    auto& header = doc.nodes.emplace_back();
    header.id = "header-bar";
    header.parent = 7;
    header.type = DocumentKind::text_block;
    header.text = "Header";
    header.style.height = 32.0;
    header.style.anchor = DocumentAnchor{0.0, 0.0, 0.0, std::nullopt};

    auto& badge = doc.nodes.emplace_back();
    badge.id = "corner-badge";
    badge.parent = 7;
    badge.type = DocumentKind::text_block;
    badge.text = "v1";
    badge.style.width = 60.0;
    badge.style.height = 24.0;
    badge.style.anchor = DocumentAnchor{std::nullopt, std::nullopt, 8.0, 6.0};

    // 넓은 화면(>= 800px) 브레이크포인트 규칙: Stack 가로, Grid 2열, Anchor 컨테이너 너비 600
    DocumentRule wide_stack;
    wide_stack.selector.push_back({DocumentKind::stack_panel, "nav-stack", {}, DocumentState::none, false, DocumentRelation::none});
    wide_stack.min_width = 800.0;
    wide_stack.style.horizontal = true;
    doc.rules.push_back(wide_stack);

    DocumentRule wide_grid;
    wide_grid.selector.push_back({DocumentKind::grid, "cards-grid", {}, DocumentState::none, false, DocumentRelation::none});
    wide_grid.min_width = 800.0;
    wide_grid.style.grid_columns = 2;
    doc.rules.push_back(wide_grid);

    DocumentRule wide_anchor;
    wide_anchor.selector.push_back({DocumentKind::panel, "anchor-host", {}, DocumentState::none, false, DocumentRelation::none});
    wide_anchor.min_width = 800.0;
    wide_anchor.style.width = 600.0;
    doc.rules.push_back(wide_anchor);

    auto session_res = DocumentSession::create(std::move(doc));
    CHECK(session_res.has_value());
    auto& session = **session_res;

    // 좁은 뷰포트(480px): Stack 세로, Grid 1열, Anchor host width=400
    CHECK(session.render({{480.0, 480.0}, {}}).has_value());
    CHECK(near(session.activeBreakpointWidth(), 480.0));
    const auto ns1 = session.resolvedBounds("s1");
    const auto ns2 = session.resolvedBounds("s2");
    CHECK(ns1.has_value() && ns2.has_value());
    CHECK(near(ns1->x, ns2->x) && ns2->y > ns1->y);

    const auto ng1 = session.resolvedBounds("g1");
    const auto ng2 = session.resolvedBounds("g2");
    CHECK(ng1.has_value() && ng2.has_value());
    CHECK(near(ng1->x, ng2->x) && ng2->y > ng1->y);

    const auto nhost = session.resolvedBounds("anchor-host");
    const auto nheader = session.resolvedBounds("header-bar");
    const auto nbadge = session.resolvedBounds("corner-badge");
    CHECK(nhost.has_value() && nheader.has_value() && nbadge.has_value());
    // host width=400, padding=10 -> content width=380, height=180
    CHECK(near(nheader->x, nhost->x + 10.0) && near(nheader->y, nhost->y + 10.0) &&
          near(nheader->width, 380.0) && near(nheader->height, 32.0));
    CHECK(near(nbadge->x, nhost->x + 10.0 + 380.0 - 8.0 - 60.0) &&
          near(nbadge->y, nhost->y + 10.0 + 180.0 - 6.0 - 24.0) &&
          near(nbadge->width, 60.0) && near(nbadge->height, 24.0));

    // 넓은 뷰포트(960px): Stack 가로, Grid 2열, Anchor host width=600 -> header width=580
    CHECK(session.render({{960.0, 960.0}, {}}).has_value());
    CHECK(near(session.activeBreakpointWidth(), 960.0));
    const auto ws1 = session.resolvedBounds("s1");
    const auto ws2 = session.resolvedBounds("s2");
    CHECK(ws1.has_value() && ws2.has_value());
    CHECK(ws2->x > ws1->x && near(ws1->y, ws2->y));

    const auto wg1 = session.resolvedBounds("g1");
    const auto wg2 = session.resolvedBounds("g2");
    CHECK(wg1.has_value() && wg2.has_value());
    CHECK(wg2->x > wg1->x && near(wg1->y, wg2->y));

    const auto whost = session.resolvedBounds("anchor-host");
    const auto wheader = session.resolvedBounds("header-bar");
    const auto wbadge = session.resolvedBounds("corner-badge");
    CHECK(whost.has_value() && wheader.has_value() && wbadge.has_value());
    CHECK(near(wheader->width, 580.0));
    CHECK(near(wbadge->x, whost->x + 10.0 + 580.0 - 8.0 - 60.0));

    return 0;
}

int testTypedBindingRollbackAndCommandMap() {
    Document doc;
    auto& root = doc.nodes.emplace_back();
    root.id = "root";
    root.type = DocumentKind::window;

    auto& title = doc.nodes.emplace_back();
    title.id = "title";
    title.parent = 0;
    title.type = DocumentKind::text_block;
    title.text_field = "computed_banner";

    auto& btn = doc.nodes.emplace_back();
    btn.id = "save-btn";
    btn.parent = 0;
    btn.type = DocumentKind::button;
    btn.text = "Save";
    btn.enabled_field = "can_save";
    btn.command = "save";

    auto& box = doc.nodes.emplace_back();
    box.id = "name-box";
    box.parent = 0;
    box.type = DocumentKind::text_box;
    box.text_field = "name";
    box.command = "edit_name";

    StateStore* store_ptr = nullptr;
    std::optional<StateField> f_name, f_can_save, f_banner;
    unsigned save_calls = 0;

    auto session_res = DocumentSession::create(std::move(doc), [&](StateStore& store) -> Result<DocumentHost> {
        store_ptr = &store;
        auto name = store.define(StateValue{std::string("alpha")}, [](const StateValue& v) {
            return std::holds_alternative<std::string>(v) && !std::get<std::string>(v).empty();
        });
        auto can_save = store.define(StateValue{true});
        if (!name || !can_save) return std::unexpected(ErrorCode::invalid_argument);
        auto banner = store.defineComputed(StateType::text, [n = *name](const StateReader& r) -> Result<StateValue> {
            const auto v = r.read(n);
            if (!v) return std::unexpected(v.error());
            return StateValue{std::string("Doc: ") + std::get<std::string>(*v)};
        });
        if (!banner) return std::unexpected(banner.error());
        f_name = *name;
        f_can_save = *can_save;
        f_banner = *banner;

        DocumentHost host;
        host.fields.push_back({"name", *f_name});
        host.fields.push_back({"can_save", *f_can_save});
        host.fields.push_back({"computed_banner", *f_banner});
        host.commands.push_back({"save", DocumentCommand::Invoke{[&]() -> Result<void> {
            ++save_calls;
            return {};
        }}, ""});
        host.commands.push_back({"edit_name", DocumentCommand::Edit{[&](std::string_view proposal) -> Result<void> {
            const std::array<StateWrite, 1> w{{*f_name, StateValue{std::string(proposal)}}};
            const auto r = store.transact(w);
            return r ? Result<void>{} : std::unexpected(r.error());
        }}, "name"});
        return host;
    });
    CHECK(session_res.has_value());
    auto& session = **session_res;

    // 1) 정상 배치 바인딩 적용
    const std::array<DocumentBindingWrite, 2> good_batch{{
        {"name", StateValue{std::string("beta")}},
        {"can_save", StateValue{false}},
    }};
    const auto rev1 = session.applyBindings(good_batch);
    CHECK(rev1.has_value());
    CHECK(std::get<std::string>(*store_ptr->read(*f_name)) == "beta");
    CHECK(std::get<bool>(*store_ptr->read(*f_can_save)) == false);
    CHECK(std::get<std::string>(*store_ptr->read(*f_banner)) == "Doc: beta");

    // 2) 잘못된 타입이 섞인 배치 -> 전체 원자적 롤백(name도 beta 유지)
    const std::array<DocumentBindingWrite, 2> bad_type_batch{{
        {"name", StateValue{std::string("gamma")}},
        {"can_save", StateValue{std::string("not-bool")}},
    }};
    CHECK(!session.applyBindings(bad_type_batch).has_value());
    CHECK(std::get<std::string>(*store_ptr->read(*f_name)) == "beta");
    CHECK(std::get<bool>(*store_ptr->read(*f_can_save)) == false);

    // 3) 읽기 전용 computed 필드 쓰기 시도 -> 롤백
    const std::array<DocumentBindingWrite, 2> bad_computed_batch{{
        {"name", StateValue{std::string("delta")}},
        {"computed_banner", StateValue{std::string("override")}},
    }};
    CHECK(session.applyBindings(bad_computed_batch) == std::unexpected(ErrorCode::invalid_argument));
    CHECK(std::get<std::string>(*store_ptr->read(*f_name)) == "beta");

    // 4) validator 거부(빈 문자열) -> 롤백
    const std::array<DocumentBindingWrite, 2> bad_validator_batch{{
        {"can_save", StateValue{true}},
        {"name", StateValue{std::string("")}},
    }};
    CHECK(!session.applyBindings(bad_validator_batch).has_value());
    CHECK(std::get<bool>(*store_ptr->read(*f_can_save)) == false);
    CHECK(std::get<std::string>(*store_ptr->read(*f_name)) == "beta");

    // 5) 커맨드 맵 직접 호출 및 미존재/시그니처 불일치 거부
    CHECK(session.invokeCommand("save").has_value() && save_calls == 1);
    CHECK(session.invokeCommand("unknown") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(session.invokeCommand("edit_name") == std::unexpected(ErrorCode::invalid_argument));
    CHECK(session.invokeEditCommand("edit_name", "omega").has_value());
    CHECK(std::get<std::string>(*store_ptr->read(*f_name)) == "omega");
    CHECK(session.invokeEditCommand("save", "x") == std::unexpected(ErrorCode::invalid_argument));

    return 0;
}

int testInvalidResponsiveRulesRejected() {
    // min_width > max_width 거부
    Document bad_bp;
    auto& root = bad_bp.nodes.emplace_back();
    root.id = "r";
    root.type = DocumentKind::window;
    DocumentRule r;
    r.selector.push_back({DocumentKind::window, "r", {}, DocumentState::none, false, DocumentRelation::none});
    r.min_width = 900.0;
    r.max_width = 600.0;
    bad_bp.rules.push_back(r);
    CHECK(DocumentSession::create(std::move(bad_bp)) == std::unexpected(ErrorCode::invalid_argument));

    // grid_columns == 0 거부
    Document bad_grid;
    auto& r2 = bad_grid.nodes.emplace_back();
    r2.id = "r";
    r2.type = DocumentKind::window;
    r2.style.grid_columns = 0;
    CHECK(DocumentSession::create(std::move(bad_grid)) == std::unexpected(ErrorCode::invalid_argument));

    // NaN anchor 거부
    Document bad_anchor;
    auto& r3 = bad_anchor.nodes.emplace_back();
    r3.id = "r";
    r3.type = DocumentKind::window;
    r3.style.anchor = DocumentAnchor{std::numeric_limits<double>::quiet_NaN(), std::nullopt, std::nullopt, std::nullopt};
    CHECK(DocumentSession::create(std::move(bad_anchor)) == std::unexpected(ErrorCode::invalid_argument));

    return 0;
}

} // namespace

int main() {
    if (testResponsiveBreakpointsAndAnchor() != 0) return 1;
    if (testTypedBindingRollbackAndCommandMap() != 0) return 1;
    if (testInvalidResponsiveRulesRejected() != 0) return 1;
    std::cout << "core_document_responsive_binding_contracts: PASS\n";
    return 0;
}
