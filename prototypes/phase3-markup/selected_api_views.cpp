#include "selected_api_views.hpp"

#include <source_location>

namespace selected_api {
namespace {
using dsl::Expr;
using dsl::Statement;
using dsl::Type;

dsl::Location location(std::source_location at = std::source_location::current()) {
    return {static_cast<int>(at.line()), static_cast<int>(at.column())};
}

Expr text(std::string value, std::source_location at = std::source_location::current()) {
    return {Expr::Kind::literal, location(at), {}, std::move(value), {}};
}

Expr number(int value, std::source_location at = std::source_location::current()) {
    return {Expr::Kind::literal, location(at), {}, std::int64_t{value}, {}};
}

Expr ref(std::string name, std::source_location at = std::source_location::current()) {
    return {Expr::Kind::name, location(at), std::move(name), {}, {}};
}

Expr call(std::string name, std::vector<Expr> args = {}, std::source_location at = std::source_location::current()) {
    return {Expr::Kind::call, location(at), std::move(name), {}, std::move(args)};
}

Expr binary(std::string op, Expr lhs, Expr rhs, std::source_location at = std::source_location::current()) {
    return {Expr::Kind::binary, location(at), std::move(op), {}, {std::move(lhs), std::move(rhs)}};
}

Statement node(std::string role, Expr key, Expr layout, std::map<std::string, Expr> properties = {},
               std::source_location at = std::source_location::current()) {
    properties.emplace("layout", std::move(layout));
    return {Statement::Kind::node, location(at), std::move(role), {}, {}, std::move(key), std::move(properties), {}};
}

Statement when(Expr test, std::vector<Statement> children, std::source_location at = std::source_location::current()) {
    return {Statement::Kind::conditional, location(at), {}, {}, {}, std::move(test), {}, std::move(children)};
}

Statement use(Expr component, std::source_location at = std::source_location::current()) {
    return {Statement::Kind::component, location(at), {}, {}, {}, std::move(component), {}, {}};
}

Expr stretch(int top) {
    return call("stretch", {ref("margin"), number(top), number(32)});
}

Expr fixed(int x, int y, int width, int height) {
    return call("fixed", {number(x), number(y), number(width), number(height)});
}

Statement editor_button(std::string id, int top, std::string label, std::string command) {
    return node("button", text("editor." + id), fixed(16, top, 180, 32),
                {{"text", text(std::move(label))}, {"on", text(std::move(command))}});
}
} // namespace

dsl::Program settings_document() {
    std::vector<Statement> settings{
        node("canvas", text("settings.root"), call("fill")),
        node("label", text("settings.title"), stretch(24), {{"text", text("Settings")}}),
    };
    struct Control { const char* field; const char* role; const char* title; };
    constexpr Control controls[] = {
        {"volume", "slider", "Volume: "}, {"notifications", "toggle", "Notifications: "},
        {"language", "combo", "Language: "}, {"username", "input", "Username: "},
        {"dark", "toggle", "Dark theme: "},
    };
    int index = 0;
    for (const auto& control : controls) {
        const std::string field = control.field;
        auto top = binary("+", ref("control_y"), binary("*", ref("pitch"), number(index++)));
        settings.push_back(node(control.role, text("settings." + field),
            call("stretch", {ref("margin"), std::move(top), ref("control_height")}),
            {{"text", binary("+", text(control.title), call("string", {ref(field)}))},
             {"value", ref(field)}, {"on", text("set_" + field)}}));
    }
    settings.push_back(node("button", text("settings.save"), call("fixed", {ref("margin"), number(360), number(160), number(32)}),
        {{"text", text("Save")}, {"value", ref("save_count")}, {"enabled", ref("valid")}, {"on", text("save")}}));
    settings.push_back(when({Expr::Kind::negate, location(), {}, {}, {ref("valid")}}, {
        node("error", text("settings.validation"), stretch(416), {{"text", text("Username must contain 1 to 32 characters")}}),
    }));
    return {"selected_api_views.cpp", "settings", std::move(settings), {}};
}

dsl::Program dashboard_document() {
    dsl::Component metric{"MetricCard", location(), {
        {"key", Type::string, location()}, {"caption", Type::string, location()}, {"amount", Type::integer, location()},
        {"position", Type::integer, location()}, {"columns", Type::integer, location()},
    }, {
        node("metric", ref("key"), call("grid", {ref("position"), ref("columns"), ref("margin"),
                                               ref("card_top"), ref("gap"), ref("card_height")}),
            {{"text", binary("+", binary("+", ref("caption"), text(" = ")), call("string", {ref("amount")}))},
             {"value", ref("amount")}}),
    }};
    Statement cards{Statement::Kind::repeat, location(), {}, "card", "cards", {}, {}, {
        use(call("MetricCard", {binary("+", text("dashboard.card."), ref("card.id")), ref("card.title"), ref("card.value"),
             ref("index"), call("select", {binary(">=", ref("width"), ref("breakpoint")), ref("wide_columns"), ref("narrow_columns")})})),
    }};
    return {"selected_api_views.cpp", "dashboard", {
        node("canvas", text("dashboard.root"), call("fill"), {{"value", ref("dark")}}),
        node("label", text("dashboard.status"), stretch(24), {{"text", call("title", {ref("status")})}, {"value", ref("status")}}),
        when(binary("==", ref("status"), text("ready")), {
            std::move(cards),
            node("button", text("dashboard.update-latency"), fixed(24, 500, 180, 32),
                {{"text", text("Update latency")}, {"on", text("update_latency")}}),
        }),
        when(binary("==", ref("status"), text("error")), {
            node("error", text("dashboard.error"), stretch(100), {{"text", ref("connection_error")}}),
            node("button", text("dashboard.retry"), call("fixed", {ref("margin"), number(156), number(160), number(32)}),
                {{"text", text("Retry")}, {"on", text("retry")}}),
        }),
    }, {{"MetricCard", std::move(metric)}}};
}

dsl::Program editor_document() {
    dsl::Component inspector{"InspectorRow", location(), {
        {"key", Type::string, location()}, {"row_top", Type::integer, location()}, {"caption", Type::string, location()},
    }, {
        node("label", ref("key"), call("fixed", {
            call("select", {ref("dock_left"), number(16), number(736)}), ref("row_top"), number(192), number(32),
        }), {{"text", binary("+", ref("caption"), ref("selected"))}, {"value", ref("selected")}}),
    }};
    return {"selected_api_views.cpp", "editor", {
        node("canvas", text("editor.root"), call("fill")),
        node("label", text("editor.explorer"), fixed(16, 16, 180, 32), {{"text", text("Explorer")}}),
        editor_button("select-camera", 56, "Camera", "select_camera"),
        editor_button("dock", 96, "Move Inspector", "move_dock"),
        editor_button("splitter", 136, "Resize Viewport", "resize_viewport"),
        editor_button("viewport-toggle", 176, "Toggle Viewport", "toggle_viewport"),
        when(ref("viewport_attached"), {
            node("label", text("editor.viewport"), call("fixed", {
                call("select", {ref("dock_left"), number(240), number(216)}), number(144),
                call("select", {ref("wide_viewport"), number(512), number(480)}), number(296),
            }), {{"text", text("Viewport")}}),
        }),
        use(call("InspectorRow", {text("editor.scene.selection"), number(244), text("Scene: ")})),
        use(call("InspectorRow", {text("editor.preview.selection"), number(288), text("Preview: ")})),
    }, {{"InspectorRow", std::move(inspector)}}};
}
} // namespace selected_api
