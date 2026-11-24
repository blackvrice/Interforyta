#pragma once
#include "recording.hpp"
#include <algorithm>
#include <charconv>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <utility>
#ifdef GUI_MODEL_COPY_COUNTS
#include "transaction_probe.hpp"
#endif

// Candidate B only. A typed AST interpreter; no dependency on candidate A's engine.
namespace graphics_ui::declarative_dsl {
namespace pc = prototype_contract;
struct Location { int line = 1, column = 1; };
struct ComponentCall { std::string name; Location at; };
class Diagnostic : public std::runtime_error {
    static std::string format(const std::string& file, Location at, const std::string& id, const std::string& message,
                              const std::vector<ComponentCall>& calls) {
        std::string text = file + ":" + std::to_string(at.line) + ":" + std::to_string(at.column) + ": " + id + ": " + message;
        for (const auto& call : calls) text += " [component " + call.name + " at " + file + ":" + std::to_string(call.at.line) + ":" + std::to_string(call.at.column) + "]";
        return text;
    }
public:
    std::string file, code, message;
    Location location;
    std::vector<ComponentCall> component_calls;
    Diagnostic(std::string file, Location at, std::string id, std::string detail, std::vector<ComponentCall> calls = {})
        : std::runtime_error(format(file, at, id, detail, calls)), file(std::move(file)), code(std::move(id)), message(std::move(detail)), location(at), component_calls(std::move(calls)) {}
};
inline Diagnostic component_error(const std::string& file, const Diagnostic& error, std::string name, Location at) {
    auto calls = error.component_calls; calls.insert(calls.begin(), ComponentCall{std::move(name), at});
    return Diagnostic(file, error.location, error.code, error.message, std::move(calls));
}
struct Token { std::string text, kind; Location at; };
inline std::vector<Token> tokenize(std::string_view source, const std::string& file) {
    if (source.size() > 131072) throw Diagnostic(file, {}, "E_LIMIT", "source exceeds 128 KiB");
    std::vector<Token> tokens;
    std::size_t offset = 0;
    Location at;
    auto take = [&] { char c = source[offset++]; if (c == '\n') { ++at.line; at.column = 1; } else ++at.column; return c; };
    auto alpha = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    while (offset < source.size()) {
        const char c = source[offset];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { take(); continue; }
        if (source.substr(offset, 2) == "//") { while (offset < source.size() && source[offset] != '\n') take(); continue; }
        const auto start = at;
        std::string text, kind;
        if (alpha(c)) {
            kind = "name";
            while (offset < source.size() && (alpha(source[offset]) || (source[offset] >= '0' && source[offset] <= '9') || source[offset] == '.')) text += take();
        } else if (c >= '0' && c <= '9') {
            kind = "number";
            while (offset < source.size() && source[offset] >= '0' && source[offset] <= '9') text += take();
        } else if (c == '"') {
            kind = "string"; take();
            while (offset < source.size() && source[offset] != '"') {
                char item = take();
                if (item == '\\') {
                    if (offset == source.size()) throw Diagnostic(file, start, "E_PARSE", "unfinished string escape");
                    item = take();
                    if (item == 'n') item = '\n'; else if (item == 't') item = '\t';
                    else if (item != '"' && item != '\\') throw Diagnostic(file, start, "E_PARSE", "unsupported string escape");
                } else if (static_cast<unsigned char>(item) < 32) throw Diagnostic(file, start, "E_PARSE", "control character in string");
                text += item;
            }
            if (offset == source.size()) throw Diagnostic(file, start, "E_PARSE", "unterminated string");
            take();
            try { (void)research::utf8_length(text); } catch (const std::invalid_argument&) { throw Diagnostic(file, start, "E_PARSE", "invalid UTF-8 string"); }
        } else {
            kind = "symbol"; text += take();
            if ((text == "=" || text == ">" || text == "!") && offset < source.size() && source[offset] == '=') text += take();
            if (std::string_view("{}():;,+*!=>").find(c) == std::string_view::npos)
                throw Diagnostic(file, start, "E_PARSE", "unexpected character");
        }
        tokens.push_back({std::move(text), std::move(kind), start});
        if (tokens.size() > 32768) throw Diagnostic(file, start, "E_LIMIT", "too many tokens");
    }
    tokens.push_back({"", "end", at});
    return tokens;
}
enum class Type { null_value, boolean, integer, string };
inline Type type_of(const pc::Value& value) { return static_cast<Type>(value.index()); }
struct Expr {
    enum class Kind { literal, name, call, binary, negate } kind;
    Location at;
    std::string name;
    pc::Value value;
    std::vector<Expr> args;
};
struct Statement {
    enum class Kind { node, conditional, repeat, component } kind;
    Location at;
    std::string role, variable, collection;
    Expr expression;
    std::map<std::string, Expr> properties;
    std::vector<Statement> children;
};
struct Parameter { std::string name; Type type; Location at; };
struct Component { std::string name; Location at; std::vector<Parameter> parameters; std::vector<Statement> body; };
struct Program { std::string file, workload; std::vector<Statement> statements; std::map<std::string, Component> components; };
struct ExecutionCounters { std::uint64_t frontend_calls{}, interpreted_frames{}, compiled_frames{}; };
inline ExecutionCounters execution_counters;
class Parser {
    std::string file_;
    std::vector<Token> tokens_;
    std::size_t cursor_{};
    const Token& token() const { return tokens_[cursor_]; }
    Token take() { return tokens_[cursor_++]; }
    [[noreturn]] void fail(std::string message) const { throw Diagnostic(file_, token().at, "E_PARSE", std::move(message)); }
    bool accept(std::string_view text) {
        if (token().kind != "symbol" && token().kind != "name") return false;
        if (token().text != text) return false;
        take(); return true;
    }
    void expect(std::string_view text) { if (!accept(text)) fail("expected '" + std::string(text) + "'"); }
    std::string name() { if (token().kind != "name") fail("expected identifier"); return take().text; }
    static int precedence(const Token& item) {
        if (item.kind != "symbol") return -1;
        return item.text == "*" ? 3 : item.text == "+" ? 2 : (item.text == "==" || item.text == "!=" || item.text == ">=") ? 1 : -1;
    }
    Expr expression(int minimum = 0, int depth = 0) {
        if (depth > 64) throw Diagnostic(file_, token().at, "E_LIMIT", "expression nesting exceeds 64");
        auto item = take();
        Expr result{Expr::Kind::literal, item.at, {}, {}, {}};
        if (item.kind == "string") result.value = item.text;
        else if (item.kind == "number") {
            std::int64_t value{};
            auto parsed = std::from_chars(item.text.data(), item.text.data() + item.text.size(), value);
            if (parsed.ec != std::errc{}) throw Diagnostic(file_, item.at, "E_PARSE", "integer literal out of range");
            result.value = value;
        } else if (item.kind == "name") {
            if (item.text == "true" || item.text == "false") result.value = item.text == "true";
            else {
                result.kind = Expr::Kind::name; result.name = item.text;
                if (accept("(")) {
                    result.kind = Expr::Kind::call;
                    if (!accept(")")) {
                        do { result.args.push_back(expression(0, depth + 1)); } while (accept(","));
                        expect(")");
                    }
                }
            }
        } else if (item.text == "!" && item.kind == "symbol") {
            result.kind = Expr::Kind::negate;
            result.args.push_back(expression(4, depth + 1));
        } else if (item.text == "(" && item.kind == "symbol") {
            result = expression(0, depth + 1); expect(")");
        } else throw Diagnostic(file_, item.at, "E_PARSE", "expected expression");
        while (precedence(token()) >= minimum) {
            auto op = take();
            auto rhs = expression(precedence(op) + 1, depth + 1);
            result = {Expr::Kind::binary, op.at, op.text, {}, {std::move(result), std::move(rhs)}};
            // Left-associated chains are bounded too, not only recursive parser calls.
            if (++depth > 64) throw Diagnostic(file_, op.at, "E_LIMIT", "expression chain exceeds 64");
        }
        return result;
    }
    std::vector<Statement> block(int depth) {
        if (depth > 64) throw Diagnostic(file_, token().at, "E_LIMIT", "block nesting exceeds 64");
        expect("{");
        std::vector<Statement> result;
        while (!accept("}")) {
            if (token().kind == "end") fail("expected '}'");
            auto at = token().at;
            if (accept("when")) {
                auto condition = expression();
                result.push_back({Statement::Kind::conditional, at, {}, {}, {}, std::move(condition), {}, block(depth + 1)});
            } else if (accept("repeat")) {
                auto variable = name(); expect("in"); auto collection = name();
                result.push_back({Statement::Kind::repeat, at, {}, std::move(variable), std::move(collection), {}, {}, block(depth + 1)});
            } else if (accept("use")) {
                auto call = expression(); expect(";");
                if (call.kind != Expr::Kind::call) throw Diagnostic(file_, call.at, "E_PARSE", "use requires a named component call");
                result.push_back({Statement::Kind::component, at, {}, {}, {}, std::move(call), {}, {}});
            } else {
                auto role = name(); auto identity = expression(); expect("{");
                std::map<std::string, Expr> properties;
                while (!accept("}")) {
                    auto key_location = token().at;
                    auto key = name(); expect(":"); auto value = expression(); expect(";");
                    if (!properties.emplace(key, std::move(value)).second) throw Diagnostic(file_, key_location, "E_PARSE", "duplicate property '" + key + "'");
                }
                result.push_back({Statement::Kind::node, at, std::move(role), {}, {}, std::move(identity), std::move(properties), {}});
            }
        }
        return result;
    }
public:
    Parser(std::string_view source, std::string file) : file_(std::move(file)), tokens_(tokenize(source, file_)) {}
    Program parse() {
        std::map<std::string, Component> components;
        while (accept("component")) {
            auto at = token().at; auto component_name = name();
            if (component_name.find('.') != std::string::npos) throw Diagnostic(file_, at, "E_NAME", "component name must be a bare identifier");
            expect("("); std::vector<Parameter> parameters; std::set<std::string> names;
            if (!accept(")")) {
                do {
                    auto param_at = token().at; auto param = name(); expect(":"); auto type_at = token().at; auto type_name = name();
                    if (param.find('.') != std::string::npos || !names.insert(param).second) throw Diagnostic(file_, param_at, "E_NAME", "invalid/duplicate component parameter");
                    auto type = type_name == "string" ? Type::string : type_name == "int" ? Type::integer : type_name == "bool" ? Type::boolean : Type::null_value;
                    if (type == Type::null_value) throw Diagnostic(file_, type_at, "E_TYPE", "component parameter requires string/int/bool");
                    parameters.push_back({std::move(param), type, param_at});
                } while (accept(","));
                expect(")");
            }
            auto body = block(0);
            if (!components.emplace(component_name, Component{component_name, at, std::move(parameters), std::move(body)}).second)
                throw Diagnostic(file_, at, "E_NAME", "duplicate component definition");
        }
        expect("view"); auto workload = name(); auto statements = block(0);
        if (token().kind != "end") fail("unexpected text after view");
        return {file_, std::move(workload), std::move(statements), std::move(components)};
    }
};
using Record = std::map<std::string, pc::Value>;
struct Environment {
    Record values;
    std::map<std::string, std::vector<Record>> collections;
};
#ifdef GUI_MODEL_COPY_COUNTS
}
namespace graphics_ui::transaction_probe {
template<> struct PayloadTraits<declarative_dsl::Environment> {
    static Payload describe(const declarative_dsl::Environment& env) {
        Payload result{true, 0, 0, env.values.size()};
        for (const auto& [name, rows] : env.collections) {
            (void)name; result.records += rows.size();
            for (const auto& row : rows) result.fields += row.size();
        }
        return result;
    }
};
}
namespace graphics_ui::declarative_dsl {
#endif
struct ScopeCounters {
    std::uint64_t forks{}, deep_environment_copies{}, collection_records_copied{}, scalar_bindings_copied{},
                  bindings_written{}, lookups{}, local_hits{}, global_hits{}, missing_lookups{};
};
inline ScopeCounters scope_counters;
#if defined(GUI_DSL_SHARED_SCOPES) && defined(GUI_DSL_COPY_SCOPES)
#error "Choose one explicit DSL scope policy"
#endif
#if defined(GUI_DSL_SHARED_SCOPES) || (!defined(GUI_DSL_COPY_SCOPES) && defined(GUI_DSL_DEFAULT_SHARED_SCOPES))
inline constexpr bool shared_scopes = true;
#else
inline constexpr bool shared_scopes = false;
#endif
// Evaluation-only borrowed global data. No Scope or reference escapes synchronous rendering.
class EvaluationScope {
    const Environment* root_;
    std::optional<Environment> owned_;
    Record locals_;
    const Environment& visible() const { return owned_ ? *owned_ : *root_; }
public:
    EvaluationScope(const Environment& root) : root_(&root) {}
    EvaluationScope(Environment&&) = delete;
    EvaluationScope(const EvaluationScope&) = delete;
    EvaluationScope& operator=(const EvaluationScope&) = delete;
    EvaluationScope(EvaluationScope&&) noexcept = default;
    EvaluationScope& operator=(EvaluationScope&&) noexcept = default;
    const Environment& root() const { return *root_; }
    const std::vector<Record>& records(const std::string& name) const {
        return (shared_scopes ? *root_ : visible()).collections.at(name);
    }
    EvaluationScope fork() const {
        EvaluationScope next(*root_);
        if constexpr (shared_scopes) next.locals_ = locals_;
        else next.owned_.emplace(visible());
#ifdef GUI_DSL_SCOPE_COUNTS
        ++scope_counters.forks;
        if constexpr (shared_scopes) scope_counters.scalar_bindings_copied += locals_.size();
        else {
            ++scope_counters.deep_environment_copies;
            scope_counters.scalar_bindings_copied += visible().values.size();
            for (const auto& [name, rows] : visible().collections) { (void)name; scope_counters.collection_records_copied += rows.size(); }
        }
#endif
        return next;
    }
    void bind(const std::string& name, pc::Value value) {
        if constexpr (shared_scopes) locals_[name] = std::move(value);
        else {
            if (!owned_) throw std::logic_error("Binding requires a child evaluation scope");
            owned_->values[name] = std::move(value);
        }
#ifdef GUI_DSL_SCOPE_COUNTS
        ++scope_counters.bindings_written;
#endif
    }
    const pc::Value* find(const std::string& name) const {
#ifdef GUI_DSL_SCOPE_COUNTS
        ++scope_counters.lookups;
#endif
        if constexpr (shared_scopes) if (auto found = locals_.find(name); found != locals_.end()) {
#ifdef GUI_DSL_SCOPE_COUNTS
            ++scope_counters.local_hits;
#endif
            return &found->second;
        }
        const auto& values = (shared_scopes ? *root_ : visible()).values;
        if (auto found = values.find(name); found != values.end()) {
#ifdef GUI_DSL_SCOPE_COUNTS
            ++scope_counters.global_hits;
#endif
            return &found->second;
        }
#ifdef GUI_DSL_SCOPE_COUNTS
        ++scope_counters.missing_lookups;
#endif
        return nullptr;
    }
};
struct Schema {
    std::map<std::string, Type> values;
    std::map<std::string, std::map<std::string, Type>> collections;
};
struct Action { Type argument; std::function<void(Environment&, const pc::Value&)> invoke; };
using Actions = std::map<std::string, Action>;
inline std::string type_name(Type type) {
    switch (type) {
    case Type::null_value: return "null";
    case Type::boolean: return "bool";
    case Type::integer: return "int";
    case Type::string: return "string";
    }
    return {};
}
inline void validate_schema(const Schema& schema, const std::string& file) {
    auto binding = [&](const std::string& name, Type type, const std::string& path) {
        if (name.empty() || type_name(type).empty()) throw Diagnostic(file, {}, "E_TYPE", "invalid schema declaration at " + path);
    };
    for (const auto& [name, type] : schema.values) binding(name, type, "values." + name);
    for (const auto& [name, fields] : schema.collections) {
        if (name.empty()) throw Diagnostic(file, {}, "E_TYPE", "invalid schema declaration at collections");
        for (const auto& [field, type] : fields) binding(field, type, "collections." + name + "." + field);
    }
}
inline void validate_environment(const Environment& env, const Schema& schema, const std::string& file) {
    auto fail = [&](const std::string& path, const std::string& reason) { throw Diagnostic(file, {}, "E_TYPE", "schema mismatch at " + path + ": " + reason); };
    for (const auto& [name, type] : schema.values) {
        auto found = env.values.find(name);
        if (found == env.values.end()) fail("values." + name, "missing binding");
        if (type_of(found->second) != type) fail("values." + name, "expected " + type_name(type));
    }
    for (const auto& [name, value] : env.values) { (void)value; if (!schema.values.contains(name)) fail("values." + name, "undeclared binding"); }
    for (const auto& [name, fields] : schema.collections) {
        auto found = env.collections.find(name);
        if (found == env.collections.end()) fail("collections." + name, "missing collection");
        for (std::size_t index = 0; index < found->second.size(); ++index) {
            const auto& row = found->second[index]; const auto prefix = "collections." + name + '[' + std::to_string(index) + ']';
            for (const auto& [field, type] : fields) {
                auto value = row.find(field);
                if (value == row.end()) fail(prefix + '.' + field, "missing field");
                if (type_of(value->second) != type) fail(prefix + '.' + field, "expected " + type_name(type));
            }
            for (const auto& [field, value] : row) { (void)value; if (!fields.contains(field)) fail(prefix + '.' + field, "undeclared field"); }
        }
    }
    for (const auto& [name, rows] : env.collections) { (void)rows; if (!schema.collections.contains(name)) fail("collections." + name, "undeclared collection"); }
}
inline Schema schema_of(const Environment& environment) {
    Schema result;
    for (const auto& [key, value] : environment.values) result.values[key] = type_of(value);
    for (const auto& [key, records] : environment.collections) {
        if (records.empty()) throw std::invalid_argument("DSL initial collection needs a record schema");
        auto& fields = result.collections[key];
        for (const auto& [field, value] : records.front()) fields[field] = type_of(value);
        for (const auto& record : records) {
            if (record.size() != result.collections[key].size()) throw std::invalid_argument("DSL initial record fields differ");
            for (const auto& [field, type] : result.collections[key]) if (!record.contains(field) || type_of(record.at(field)) != type)
                throw std::invalid_argument("DSL initial record types differ");
        }
    }
    return result;
}
class Checker {
    const Program& program_;
    const Actions& actions_;
    [[noreturn]] void fail(Location at, std::string code, std::string text) const { throw Diagnostic(program_.file, at, std::move(code), std::move(text)); }
public:
    Checker(const Program& program, const Actions& actions) : program_(program), actions_(actions) {}
    Type type(const Expr& expr, const Schema& schema) const {
        if (expr.kind == Expr::Kind::literal) return type_of(expr.value);
        if (expr.kind == Expr::Kind::name) {
            auto found = schema.values.find(expr.name);
            if (found == schema.values.end()) fail(expr.at, "E_NAME", "unknown binding '" + expr.name + "'");
            return found->second;
        }
        if (expr.kind == Expr::Kind::negate) {
            if (type(expr.args[0], schema) != Type::boolean) fail(expr.at, "E_TYPE", "! requires bool");
            return Type::boolean;
        }
        std::vector<Type> args;
        for (const auto& arg : expr.args) args.push_back(type(arg, schema));
        if (expr.kind == Expr::Kind::binary) {
            if (args[0] != args[1]) fail(expr.at, "E_TYPE", "binary operands differ");
            if (expr.name == "==" || expr.name == "!=") return Type::boolean;
            if (expr.name == ">=" && args[0] == Type::integer) return Type::boolean;
            if (expr.name == "+" && (args[0] == Type::string || args[0] == Type::integer)) return args[0];
            if (expr.name == "*" && args[0] == Type::integer) return Type::integer;
        } else {
            if (expr.name == "string" && args.size() == 1) return Type::string;
            if (expr.name == "title" && args == std::vector{Type::string}) return Type::string;
            if (expr.name == "select" && args.size() == 3 && args[0] == Type::boolean && args[1] == args[2]) return args[1];
        }
        fail(expr.at, "E_TYPE", "invalid operator/function '" + expr.name + "'");
    }
    void statements(const std::vector<Statement>& list, Schema schema) const {
        for (const auto& statement : list) {
            if (statement.kind == Statement::Kind::component) {
                auto found = program_.components.find(statement.expression.name);
                if (found == program_.components.end()) fail(statement.expression.at, "E_NAME", "unknown component '" + statement.expression.name + "'");
                const auto& parameters = found->second.parameters;
                if (parameters.size() != statement.expression.args.size()) fail(statement.expression.at, "E_TYPE", "component argument count differs");
                for (std::size_t index = 0; index < parameters.size(); ++index)
                    if (type(statement.expression.args[index], schema) != parameters[index].type)
                        fail(statement.expression.args[index].at, "E_TYPE", "component argument type differs: " + parameters[index].name);
            } else if (statement.kind == Statement::Kind::conditional) {
                if (type(statement.expression, schema) != Type::boolean) fail(statement.at, "E_TYPE", "when requires bool");
                statements(statement.children, schema);
            } else if (statement.kind == Statement::Kind::repeat) {
                auto collection = schema.collections.find(statement.collection);
                if (collection == schema.collections.end()) fail(statement.at, "E_NAME", "unknown collection '" + statement.collection + "'");
                if (schema.values.contains(statement.variable) || schema.values.contains("index")) fail(statement.at, "E_NAME", "repeat scope shadows binding");
                auto nested = schema;
                nested.values["index"] = Type::integer;
                for (const auto& [key, value] : collection->second) {
                    auto name = statement.variable + "." + key;
                    if (nested.values.contains(name)) fail(statement.at, "E_NAME", "repeat binding collision");
                    nested.values[name] = value;
                }
                statements(statement.children, nested);
            } else {
                static const std::set<std::string> roles{"canvas", "label", "slider", "toggle", "combo", "input", "button", "metric", "error"};
                if (!roles.contains(statement.role)) fail(statement.at, "E_NAME", "unknown element role '" + statement.role + "'");
                if (type(statement.expression, schema) != Type::string) fail(statement.at, "E_TYPE", "element ID requires string");
                if (!statement.properties.contains("layout")) fail(statement.at, "E_TYPE", "missing layout");
                const auto value_type = statement.role == "slider" || statement.role == "metric" ? Type::integer
                    : statement.role == "toggle" ? Type::boolean : Type::string;
                const bool typed_value = statement.role == "slider" || statement.role == "metric" || statement.role == "toggle"
                    || statement.role == "combo" || statement.role == "input";
                if (typed_value && !statement.properties.contains("value")) fail(statement.at, "E_TYPE", "control/metric requires value");
                for (const auto& [key, expr] : statement.properties) {
                    if (key == "layout") {
                        const auto arity = expr.name == "fill" ? 0 : expr.name == "fixed" ? 4 : expr.name == "stretch" ? 3 : expr.name == "grid" ? 6 : -1;
                        if (expr.kind != Expr::Kind::call || arity < 0 || expr.args.size() != static_cast<std::size_t>(arity)) fail(expr.at, "E_TYPE", "invalid layout call");
                        for (const auto& arg : expr.args) if (type(arg, schema) != Type::integer) fail(arg.at, "E_TYPE", "layout argument requires int");
                    } else if (key == "on") {
                        if (expr.kind != Expr::Kind::literal || type_of(expr.value) != Type::string) fail(expr.at, "E_TYPE", "on requires literal action name");
                        auto action = actions_.find(std::get<std::string>(expr.value));
                        if (action == actions_.end()) fail(expr.at, "E_NAME", "unknown action");
                        auto argument = statement.role == "slider" ? Type::integer : statement.role == "toggle" ? Type::boolean
                            : (statement.role == "combo" || statement.role == "input") ? Type::string : Type::null_value;
                        if (statement.properties.contains("argument")) argument = type(statement.properties.at("argument"), schema);
                        if (argument != action->second.argument) fail(expr.at, "E_TYPE", "control/action argument mismatch");
                    } else if (key == "text_color") {
                        const auto* color = std::get_if<std::string>(&expr.value);
                        if (expr.kind != Expr::Kind::literal || !color || color->size() != 7 || color->front() != '#' ||
                            color->find_first_not_of("0123456789abcdef", 1) != std::string::npos)
                            fail(expr.at, "E_TYPE", "text_color requires a canonical #rrggbb literal");
                    } else if (key == "argument") {
                        if (statement.role != "button" || !statement.properties.contains("on"))
                            fail(expr.at, "E_TYPE", "bound argument requires button with on");
                        (void)type(expr, schema);
                    } else {
                        if (key != "text" && key != "value" && key != "enabled") fail(expr.at, "E_NAME", "unknown property '" + key + "'");
                        auto actual = type(expr, schema);
                        if ((key == "text" && actual != Type::string) || (key == "enabled" && actual != Type::boolean)) fail(expr.at, "E_TYPE", "property '" + key + "' type differs");
                        if (key == "value" && typed_value && actual != value_type) fail(expr.at, "E_TYPE", "control/metric value type differs");
                    }
                }
            }
        }
    }
    void program(const Schema& globals) const {
        std::map<std::string, int> active;
        std::map<std::string, std::size_t> costs;
        std::map<std::string, int> heights;
        std::function<int(const std::vector<Statement>&)> height = [&](const auto& list) {
            int result = 0;
            for (const auto& statement : list) result = std::max(result, statement.kind == Statement::Kind::component
                ? heights.at(statement.expression.name) : height(statement.children));
            return result;
        };
        std::function<std::size_t(const std::vector<Statement>&, int)> count = [&](const auto& list, int depth) -> std::size_t {
            if (depth > 32) fail({}, "E_LIMIT", "component expansion depth exceeds 32");
            std::size_t total = 0;
            for (const auto& statement : list) {
                ++total;
                if (statement.kind == Statement::Kind::component) {
                    const auto& name = statement.expression.name;
                    auto found = program_.components.find(name);
                    if (found == program_.components.end()) fail(statement.expression.at, "E_NAME", "unknown component '" + name + "'");
                    if (active[name] == 1) fail(statement.expression.at, "E_COMPONENT", "recursive component '" + name + "'");
                    if (!costs.contains(name)) {
                        active[name] = 1; costs[name] = count(found->second.body, depth + 1);
                        heights[name] = 1 + height(found->second.body); active[name] = 2;
                    }
                    if (depth + heights.at(name) > 32) fail(statement.expression.at, "E_LIMIT", "component expansion depth exceeds 32");
                    total += costs[name];
                } else total += count(statement.children, depth);
                if (total > 8192) fail(statement.at, "E_LIMIT", "component expansion exceeds 8192 statements");
            }
            return total;
        };
        for (const auto& [name, component] : program_.components) {
            (void)count({Statement{Statement::Kind::component, component.at, {}, {}, {}, Expr{Expr::Kind::call, component.at, name, {}, {}}, {}, {}}}, 0);
            auto schema = globals;
            for (const auto& parameter : component.parameters) {
                if (schema.values.contains(parameter.name) || schema.collections.contains(parameter.name) || parameter.name == "true" || parameter.name == "false")
                    fail(parameter.at, "E_NAME", "component parameter shadows a global/reserved binding");
                schema.values[parameter.name] = parameter.type;
            }
            statements(component.body, schema);
        }
        (void)count(program_.statements, 0);
        statements(program_.statements, globals);
    }
};
inline Program compile(std::string_view source, std::string file, const Schema& schema, const Actions& actions) {
    ++execution_counters.frontend_calls;
    auto program = Parser(source, std::move(file)).parse();
    Checker(program, actions).program(schema);
    return program;
}

class Interpreter {
    const Program& program_;
    [[noreturn]] void fail(Location at, std::string code, std::string text) const { throw Diagnostic(program_.file, at, std::move(code), std::move(text)); }
public:
    explicit Interpreter(const Program& program) : program_(program) {}
    pc::Value evaluate(const Expr& expr, const EvaluationScope& env) const {
        if (expr.kind == Expr::Kind::literal) return expr.value;
        if (expr.kind == Expr::Kind::name) {
            auto found = env.find(expr.name);
            if (!found) fail(expr.at, "E_NAME", "missing runtime binding '" + expr.name + "'");
            return *found;
        }
        if (expr.kind == Expr::Kind::negate) return !std::get<bool>(evaluate(expr.args[0], env));
        auto first = evaluate(expr.args[0], env);
        if (expr.kind == Expr::Kind::call) {
            if (expr.name == "select") return evaluate(expr.args[std::get<bool>(first) ? 1 : 2], env);
            if (expr.name == "title") {
                auto text = std::get<std::string>(first);
                if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') text[0] = static_cast<char>(text[0] - 'a' + 'A');
                return text;
            }
            return std::visit([](const auto& item) -> std::string {
                using T = std::decay_t<decltype(item)>;
                if constexpr (std::is_same_v<T, std::string>) return item;
                else if constexpr (std::is_same_v<T, bool>) return item ? "true" : "false";
                else if constexpr (std::is_same_v<T, std::monostate>) return "null";
                else return std::to_string(item);
            }, first);
        }
        auto second = evaluate(expr.args[1], env);
        if (expr.name == "==") return first == second;
        if (expr.name == "!=") return first != second;
        if (expr.name == ">=") return std::get<std::int64_t>(first) >= std::get<std::int64_t>(second);
        if (type_of(first) == Type::string) return std::get<std::string>(first) + std::get<std::string>(second);
        auto a = std::get<std::int64_t>(first), b = std::get<std::int64_t>(second);
        const auto maximum = std::numeric_limits<std::int64_t>::max();
        if (a < 0 || b < 0 || (expr.name == "+" ? a > maximum - b : b && a > maximum / b))
            fail(expr.at, "E_RANGE", "arithmetic requires nonnegative, nonoverflowing integers");
        return expr.name == "+" ? a + b : a * b;
    }
    pc::Rect bounds(const Expr& expr, const EvaluationScope& env, int width, int height) const {
        std::vector<std::int64_t> args;
        for (const auto& argument : expr.args) {
            auto value = std::get<std::int64_t>(evaluate(argument, env));
            if (value < 0 || value > 1048576) fail(argument.at, "E_LAYOUT", "layout argument outside 0..1048576");
            args.push_back(value);
        }
        std::int64_t x = 0, y = 0, w = width, h = height;
        if (expr.name == "fixed") { x = args[0]; y = args[1]; w = args[2]; h = args[3]; }
        else if (expr.name == "stretch") { x = args[0]; y = args[1]; w = width - 2 * x; h = args[2]; }
        else if (expr.name == "grid") {
            auto index = args[0], columns = args[1], margin = args[2], top = args[3], gap = args[4]; h = args[5];
            if (!columns) fail(expr.at, "E_LAYOUT", "grid columns must be positive");
            w = (width - 2 * margin - (columns - 1) * gap) / columns;
            x = margin + index % columns * (w + gap); y = top + index / columns * (h + gap);
        }
        if (w <= 0 || h <= 0 || x < 0 || y < 0 || x > 1048576 || y > 1048576 || w > 1048576 || h > 1048576)
            fail(expr.at, "E_LAYOUT", "invalid resulting bounds");
        return {static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h)};
    }
    struct Result { pc::Frame frame; std::map<std::string, std::string> events; std::map<std::string, pc::Value> arguments; };
    Result run(const Environment& environment, int sequence, std::string event) const {
        auto width = std::get<std::int64_t>(environment.values.at("width")), height = std::get<std::int64_t>(environment.values.at("height"));
        if (width <= 0 || height <= 0 || width > 1048576 || height > 1048576) fail({}, "E_LAYOUT", "invalid viewport");
        Result result{{program_.workload, sequence, std::move(event), static_cast<int>(width), static_cast<int>(height), {}, {}}, {}};
        std::set<std::string> ids;
        std::size_t execution_steps = 0;
        const EvaluationScope root_scope(environment);
        std::function<void(const std::vector<Statement>&, const EvaluationScope&)> visit = [&](const auto& list, const EvaluationScope& env) {
            for (const auto& statement : list) {
                if (++execution_steps > 131072) fail(statement.at, "E_LIMIT", "view execution exceeds 131072 statements");
                if (statement.kind == Statement::Kind::component) {
                    const auto& component = program_.components.at(statement.expression.name);
                    try {
                        auto nested = root_scope.fork();
                        for (std::size_t index = 0; index < component.parameters.size(); ++index)
                            nested.bind(component.parameters[index].name, evaluate(statement.expression.args[index], env));
                        visit(component.body, nested);
                    } catch (const Diagnostic& error) { throw component_error(program_.file, error, component.name, statement.expression.at); }
                } else if (statement.kind == Statement::Kind::conditional) {
                    if (std::get<bool>(evaluate(statement.expression, env))) visit(statement.children, env);
                } else if (statement.kind == Statement::Kind::repeat) {
                    const auto& records = env.records(statement.collection);
                    if (records.size() > 4096) fail(statement.at, "E_LIMIT", "repeat exceeds 4096 records");
                    for (std::size_t index = 0; index < records.size(); ++index) {
                        if (++execution_steps > 131072) fail(statement.at, "E_LIMIT", "view execution exceeds 131072 statements");
                        auto nested = env.fork();
                        nested.bind("index", static_cast<std::int64_t>(index));
                        for (const auto& [key, value] : records[index]) nested.bind(statement.variable + "." + key, value);
                        visit(statement.children, nested);
                    }
                } else {
                    auto id = std::get<std::string>(evaluate(statement.expression, env));
                    if (id.empty() || !ids.insert(id).second) fail(statement.at, "E_ID", "empty/duplicate runtime ID '" + id + "'");
                    if (ids.size() > 4096) fail(statement.at, "E_LIMIT", "view exceeds 4096 nodes");
                    pc::Node node{id, statement.role, bounds(statement.properties.at("layout"), env, result.frame.width, result.frame.height), "", {}, true};
                    for (const auto& [key, expr] : statement.properties) {
                        if (key == "text") node.text = std::get<std::string>(evaluate(expr, env));
                        else if (key == "value") node.value = evaluate(expr, env);
                        else if (key == "enabled") node.enabled = std::get<bool>(evaluate(expr, env));
                        else if (key == "on") result.events[id] = std::get<std::string>(expr.value);
                        else if (key == "argument") result.arguments[id] = evaluate(expr, env);
                    }
                    const auto prefix = std::get<bool>(env.root().values.at("dark")) ? "dark." : "light.";
                    const auto color = [&](std::string role) { return std::get<std::string>(env.root().values.at(prefix + role)); };
                    result.frame.paint.push_back({"fill_rect", id, node.bounds, color(node.role == "canvas" ? "background" : node.role == "button" ? "accent" : "surface"), ""});
                    if (!node.text.empty()) {
                        const auto foreground = statement.properties.find("text_color");
                        auto text_color = foreground == statement.properties.end() ? color(node.role == "error" ? "error" : "text")
                            : std::get<std::string>(foreground->second.value);
                        result.frame.paint.push_back({"text", id, node.bounds, std::move(text_color), node.text});
                    }
                    result.frame.nodes.push_back(std::move(node));
                }
            }
        };
        visit(program_.statements, root_scope);
        return result;
    }
};

using CompiledRenderer = std::function<Interpreter::Result(const Environment&, int, std::string)>;
using ActionSchema = std::map<std::string, Type>;
class CompiledView {
    int version_;
    std::string file_, workload_;
    Schema schema_;
    ActionSchema actions_;
    CompiledRenderer renderer_;
public:
    CompiledView(int version, std::string file, std::string workload, Schema schema, ActionSchema actions, CompiledRenderer renderer)
        : version_(version), file_(std::move(file)), workload_(std::move(workload)), schema_(std::move(schema)), actions_(std::move(actions)), renderer_(std::move(renderer)) {}
    int version() const { return version_; }
    const std::string& file() const { return file_; }
    const std::string& workload() const { return workload_; }
    const Schema& schema() const { return schema_; }
    const ActionSchema& action_arguments() const { return actions_; }
    const CompiledRenderer& renderer() const { return renderer_; }
};
inline void validate_compiled_declaration(const Schema& declared, const Schema& compiled, const std::string& file) {
    auto fail = [&](const std::string& path, const std::string& reason) { throw Diagnostic(file, {}, "E_CONTRACT", "compiled declaration mismatch at " + path + ": " + reason); };
    auto bindings = [&](const auto& actual, const auto& expected, const std::string& prefix) {
        for (const auto& [name, type] : expected) {
            auto found = actual.find(name);
            if (found == actual.end()) fail(prefix + name, "missing binding");
            if (found->second != type) fail(prefix + name, "expected " + type_name(type));
        }
        for (const auto& [name, type] : actual) { (void)type; if (!expected.contains(name)) fail(prefix + name, "undeclared binding"); }
    };
    bindings(declared.values, compiled.values, "values.");
    for (const auto& [name, fields] : compiled.collections) {
        auto found = declared.collections.find(name);
        if (found == declared.collections.end()) fail("collections." + name, "missing collection");
        bindings(found->second, fields, "collections." + name + '.');
    }
    for (const auto& [name, fields] : declared.collections) { (void)fields; if (!compiled.collections.contains(name)) fail("collections." + name, "undeclared collection"); }
}
class Session {
public:
    using Renderer = CompiledRenderer;
private:
    struct Impl {
        Environment env;
        Schema schema;
        Actions actions;
        Program program;
        Renderer renderer;
        std::uint64_t revision{}, rendered_revision{}, epoch{};
        bool rendered = false;
        Interpreter::Result snapshot;
        void act(const std::string& name, const pc::Value& value) {
            auto action = actions.find(name);
            if (action == actions.end() || type_of(value) != action->second.argument)
                throw Diagnostic(program.file, {}, "E_INPUT", "unknown action or argument type: " + name);
#ifdef GUI_MODEL_COPY_COUNTS
            transaction_probe::attempt();
#endif
            auto next = env;
#ifdef GUI_MODEL_COPY_COUNTS
            transaction_probe::copied(next);
#endif
            action->second.invoke(next, value);
            validate_environment(next, schema, program.file);
            env = std::move(next); ++revision;
        }
    };
    std::shared_ptr<Impl> impl_;
    Impl& impl() const { if (!impl_) throw std::logic_error("Moved-from DSL Session"); return *impl_; }
    static std::shared_ptr<Impl> compiled(CompiledView view, Environment env, Actions actions, std::optional<Schema> declared = {}) {
        auto fail = [&](const std::string& path, const std::string& reason) { throw Diagnostic(view.file(), {}, "E_CONTRACT", "compiled contract mismatch at " + path + ": " + reason); };
        if (view.version() != 1) fail("metadata.version", "expected 1");
        if (view.file().empty()) fail("metadata.file", "missing name");
        if (view.workload().empty()) fail("metadata.workload", "missing name");
        if (!view.renderer()) fail("metadata.renderer", "missing callback");
        validate_schema(view.schema(), view.file());
        if (declared) {
            validate_schema(*declared, view.file());
            validate_compiled_declaration(*declared, view.schema(), view.file());
        }
        for (const auto& [name, type] : view.action_arguments()) {
            if (name.empty() || type_name(type).empty()) fail("metadata.actions", "invalid signature");
            auto found = actions.find(name);
            if (found == actions.end()) fail("actions." + name, "missing action");
            if (found->second.argument != type) fail("actions." + name, "expected " + type_name(type));
            if (!found->second.invoke) fail("actions." + name, "missing callback");
        }
        validate_environment(env, view.schema(), view.file());
        auto owner = std::make_shared<Impl>();
        owner->schema = view.schema(); owner->program = {view.file(), view.workload(), {}};
        owner->renderer = view.renderer(); owner->env = std::move(env); owner->actions = std::move(actions);
        return owner;
    }
public:
    class Handle {
        std::weak_ptr<Impl> owner_;
        std::uint64_t epoch_;
        std::string id_;
        friend class Session;
        Handle(std::weak_ptr<Impl> owner, std::uint64_t epoch, std::string id) : owner_(std::move(owner)), epoch_(epoch), id_(std::move(id)) {}
    public:
        bool send(const pc::Value& value = {}) const {
            auto owner = owner_.lock();
            if (!owner || !owner->rendered || owner->epoch != epoch_ || owner->revision != owner->rendered_revision) return false;
            const auto& nodes = owner->snapshot.frame.nodes;
            auto node = std::find_if(nodes.begin(), nodes.end(), [&](const auto& node) { return node.id == id_; });
            auto action = owner->snapshot.events.find(id_);
            if (node == nodes.end() || !node->enabled || action == owner->snapshot.events.end()) return false;
            const auto argument = owner->snapshot.arguments.find(id_);
            if (argument != owner->snapshot.arguments.end() && type_of(value) != Type::null_value)
                throw Diagnostic(owner->program.file, {}, "E_INPUT", "bound button accepts no external argument");
            // Own the binding while a C++ action may replace the snapshot or public Session.
            const auto action_name = action->second;
            const pc::Value delivered = argument == owner->snapshot.arguments.end() ? value : argument->second;
            owner->act(action_name, delivered);
            return true;
        }
    };
    Session(std::string_view source, std::string file, Environment env, Actions actions) : impl_(std::make_shared<Impl>()) {
        impl_->schema = schema_of(env);
        validate_schema(impl_->schema, file);
        impl_->program = compile(source, std::move(file), impl_->schema, actions);
        impl_->env = std::move(env); impl_->actions = std::move(actions);
    }
    Session(Program program, Environment env, Actions actions) : impl_(std::make_shared<Impl>()) {
        impl_->schema = schema_of(env);
        validate_schema(impl_->schema, program.file);
        Checker(program, actions).program(impl_->schema);
        impl_->program = std::move(program);
        impl_->env = std::move(env); impl_->actions = std::move(actions);
    }
    Session(std::string file, std::string workload, Environment env, Actions actions, Renderer renderer) : impl_(std::make_shared<Impl>()) {
        if (!renderer) throw std::invalid_argument("Missing compiled DSL renderer");
        impl_->schema = schema_of(env);
        validate_schema(impl_->schema, file);
        impl_->program = {std::move(file), std::move(workload), {}};
        impl_->env = std::move(env); impl_->actions = std::move(actions); impl_->renderer = std::move(renderer);
    }
    Session(std::string_view source, std::string file, Environment env, Schema schema, Actions actions) : impl_(std::make_shared<Impl>()) {
        validate_schema(schema, file); validate_environment(env, schema, file);
        impl_->schema = std::move(schema);
        impl_->program = compile(source, std::move(file), impl_->schema, actions);
        impl_->env = std::move(env); impl_->actions = std::move(actions);
    }
    Session(std::string file, std::string workload, Environment env, Schema schema, Actions actions, Renderer renderer) : impl_(std::make_shared<Impl>()) {
        if (!renderer) throw std::invalid_argument("Missing compiled DSL renderer");
        validate_schema(schema, file); validate_environment(env, schema, file);
        impl_->schema = std::move(schema); impl_->program = {std::move(file), std::move(workload), {}};
        impl_->env = std::move(env); impl_->actions = std::move(actions); impl_->renderer = std::move(renderer);
    }
    Session(CompiledView view, Environment env, Actions actions)
        : impl_(compiled(std::move(view), std::move(env), std::move(actions))) {}
    Session(CompiledView view, Environment env, Schema declared, Actions actions)
        : impl_(compiled(std::move(view), std::move(env), std::move(actions), std::move(declared))) {}
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    Session(Session&&) noexcept = default;
    Session& operator=(Session&&) noexcept = default;
    const Environment& environment() const { return impl().env; }
    void act(const std::string& action, const pc::Value& value = {}) {
        (void)impl();
        auto owner = impl_; // A C++ action may release or move-assign the public Session.
        owner->act(action, value);
    }
    Handle handle(std::string id) const { return Handle(impl_, impl().epoch, std::move(id)); }
    void prepare(int sequence, std::string event) {
        auto& owner = impl();
        auto next = owner.renderer ? owner.renderer(owner.env, sequence, std::move(event))
                                   : Interpreter(owner.program).run(owner.env, sequence, std::move(event));
        if (owner.renderer) ++execution_counters.compiled_frames;
        else ++execution_counters.interpreted_frames;
        owner.snapshot = std::move(next); owner.rendered_revision = owner.revision; ++owner.epoch; owner.rendered = true;
    }
    pc::Frame record_prepared() const {
        const auto& owner = impl();
        if (!owner.rendered || owner.revision != owner.rendered_revision) throw std::logic_error("DSL Session requires prepare before recording");
        return owner.snapshot.frame;
    }
    pc::Frame frame(int sequence, std::string event) {
        prepare(sequence, std::move(event));
        return record_prepared();
    }
};
} // namespace graphics_ui::declarative_dsl
