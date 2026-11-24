#pragma once
#include "language.hpp"

// Runtime primitives for generated native functions, not an AST/bytecode interpreter.
namespace graphics_ui::declarative_dsl::aot {
[[noreturn]] inline void fail(const std::string& file, Location at, std::string code, std::string message) {
    throw Diagnostic(file, at, std::move(code), std::move(message));
}
inline pc::Value lookup(const Environment& env, const std::string& file, Location at, const std::string& name) {
    auto found = env.values.find(name);
    if (found == env.values.end()) fail(file, at, "E_NAME", "missing runtime binding '" + name + "'");
    return found->second;
}
inline pc::Value lookup(const EvaluationScope& env, const std::string& file, Location at, const std::string& name) {
    auto value = env.find(name);
    if (!value) fail(file, at, "E_NAME", "missing runtime binding '" + name + "'");
    return *value;
}
inline pc::Value string(const pc::Value& value) {
    return std::visit([](const auto& item) -> std::string {
        using T = std::decay_t<decltype(item)>;
        if constexpr (std::is_same_v<T, std::string>) return item;
        else if constexpr (std::is_same_v<T, bool>) return item ? "true" : "false";
        else if constexpr (std::is_same_v<T, std::monostate>) return "null";
        else return std::to_string(item);
    }, value);
}
inline pc::Value title(const pc::Value& value) {
    auto text = std::get<std::string>(value);
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') text[0] = static_cast<char>(text[0] - 'a' + 'A');
    return text;
}
inline pc::Value binary(const std::string& file, Location at, const std::string& op, pc::Value first, pc::Value second) {
    if (op == "==") return first == second;
    if (op == "!=") return first != second;
    if (op == ">=") return std::get<std::int64_t>(first) >= std::get<std::int64_t>(second);
    if (type_of(first) == Type::string) return std::get<std::string>(first) + std::get<std::string>(second);
    auto a = std::get<std::int64_t>(first), b = std::get<std::int64_t>(second);
    auto maximum = std::numeric_limits<std::int64_t>::max();
    if (a < 0 || b < 0 || (op == "+" ? a > maximum - b : b && a > maximum / b))
        fail(file, at, "E_RANGE", "arithmetic requires nonnegative, nonoverflowing integers");
    return op == "+" ? a + b : a * b;
}
struct Argument { pc::Value value; Location at; };
inline pc::Rect bounds(const std::string& file, Location at, const std::string& operation,
                       std::initializer_list<Argument> arguments, int width, int height) {
    std::vector<std::int64_t> args;
    for (const auto& argument : arguments) {
        auto number = std::get<std::int64_t>(argument.value);
        if (number < 0 || number > 1048576) fail(file, argument.at, "E_LAYOUT", "layout argument outside 0..1048576");
        args.push_back(number);
    }
    std::int64_t x = 0, y = 0, w = width, h = height;
    if (operation == "fixed") { x = args[0]; y = args[1]; w = args[2]; h = args[3]; }
    else if (operation == "stretch") { x = args[0]; y = args[1]; w = width - 2 * x; h = args[2]; }
    else if (operation == "grid") {
        auto index = args[0], columns = args[1], margin = args[2], top = args[3], gap = args[4]; h = args[5];
        if (!columns) fail(file, at, "E_LAYOUT", "grid columns must be positive");
        w = (width - 2 * margin - (columns - 1) * gap) / columns;
        x = margin + index % columns * (w + gap); y = top + index / columns * (h + gap);
    }
    if (w <= 0 || h <= 0 || x < 0 || y < 0 || x > 1048576 || y > 1048576 || w > 1048576 || h > 1048576)
        fail(file, at, "E_LAYOUT", "invalid resulting bounds");
    return {static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h)};
}
struct Output {
    std::string file;
    Interpreter::Result result;
    std::set<std::string> ids;
    std::size_t execution_steps{};
    void step(Location at) {
        if (++execution_steps > 131072) fail(file, at, "E_LIMIT", "view execution exceeds 131072 statements");
    }
    Output(std::string filename, std::string workload, const Environment& env, int sequence, std::string event) : file(std::move(filename)) {
        auto width = std::get<std::int64_t>(env.values.at("width")), height = std::get<std::int64_t>(env.values.at("height"));
        if (width <= 0 || height <= 0 || width > 1048576 || height > 1048576) fail(file, {}, "E_LAYOUT", "invalid viewport");
        result.frame = {std::move(workload), sequence, std::move(event), static_cast<int>(width), static_cast<int>(height), {}, {}};
    }
    void reserve(const std::string& id, Location at) {
        if (id.empty() || !ids.insert(id).second) fail(file, at, "E_ID", "empty/duplicate runtime ID '" + id + "'");
        if (ids.size() > 4096) fail(file, at, "E_LIMIT", "view exceeds 4096 nodes");
    }
    void finish(const Environment& env, pc::Node node, std::optional<std::string> foreground = {}) {
        const auto prefix = std::get<bool>(env.values.at("dark")) ? "dark." : "light.";
        const auto color = [&](std::string role) { return std::get<std::string>(env.values.at(prefix + role)); };
        result.frame.paint.push_back({"fill_rect", node.id, node.bounds, color(node.role == "canvas" ? "background" : node.role == "button" ? "accent" : "surface"), ""});
        if (!node.text.empty()) result.frame.paint.push_back({"text", node.id, node.bounds,
            foreground ? std::move(*foreground) : color(node.role == "error" ? "error" : "text"), node.text});
        result.frame.nodes.push_back(std::move(node));
    }
    void finish(const EvaluationScope& env, pc::Node node, std::optional<std::string> foreground = {}) {
        finish(env.root(), std::move(node), std::move(foreground));
    }
};
} // namespace graphics_ui::declarative_dsl::aot
