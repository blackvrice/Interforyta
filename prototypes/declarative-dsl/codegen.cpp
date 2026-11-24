#include "app.hpp"
#include "scope_boundary.hpp"
#include "empty_schema.hpp"
#ifdef GUI_DSL_NESTED_STATE
#include "nested_state_domain.hpp"
#endif
#ifdef GUI_DSL_LOCAL_STATE
#include "local_state_domain.hpp"
#endif
#include <filesystem>
#include <fstream>
#include <iostream>

namespace d = graphics_ui::declarative_dsl;
std::string quote(std::string_view value) {
    std::string result = "\"";
    for (unsigned char byte : value) {
        result += '\\'; result += static_cast<char>('0' + ((byte >> 6) & 7));
        result += static_cast<char>('0' + ((byte >> 3) & 7)); result += static_cast<char>('0' + (byte & 7));
    }
    return result + '"';
}
std::string location(d::Location at) { return "Location{" + std::to_string(at.line) + "," + std::to_string(at.column) + "}"; }
std::string directive_quote(std::string_view value) {
    std::string result = "\"";
    for (char c : value) { if (c == '\\' || c == '"') result += '\\'; result += c; }
    return result + '"';
}
std::string type_literal(d::Type type) {
    switch (type) {
    case d::Type::null_value: return "Type::null_value";
    case d::Type::boolean: return "Type::boolean";
    case d::Type::integer: return "Type::integer";
    case d::Type::string: return "Type::string";
    }
    throw std::invalid_argument("Unknown compiled schema type");
}
std::string compiled_metadata(const d::Program& program, const d::Schema& schema, const d::Actions& actions, const std::string& name) {
    std::set<std::string> required;
    std::function<void(const std::vector<d::Statement>&)> visit = [&](const auto& statements) {
        for (const auto& statement : statements) {
            if (auto on = statement.properties.find("on"); on != statement.properties.end()) required.insert(std::get<std::string>(on->second.value));
            visit(statement.children);
        }
    };
    visit(program.statements);
    for (const auto& [key, component] : program.components) { (void)key; visit(component.body); }
    std::string result = "inline CompiledView compiled_" + name + "() {\nSchema schema;\n";
    for (const auto& [key, type] : schema.values) result += "schema.values[" + quote(key) + "]=" + type_literal(type) + ";\n";
    for (const auto& [key, fields] : schema.collections) {
        result += "schema.collections[" + quote(key) + "]={";
        for (const auto& [field, type] : fields) result += '{' + quote(field) + ',' + type_literal(type) + "},";
        result += "};\n";
    }
    result += "return CompiledView(1," + quote(program.file) + ',' + quote(program.workload) + ",std::move(schema),{";
    for (const auto& action : required) result += '{' + quote(action) + ',' + type_literal(actions.at(action).argument) + "},";
    return result + "},render_" + name + ");}\n";
}
struct Emitter {
    const d::Program& program;
    std::ostringstream out;
    int next{};
    std::vector<d::ComponentCall> component_calls;
    void mapped(d::Location at, std::string_view context, const std::string& code) {
        out << "// gui-map {\"source_file\":";
        d::pc::detail::string(out, program.file);
        out << ",\"source_line\":" << at.line << ",\"source_column\":" << at.column << ",\"context\":";
        d::pc::detail::string(out, context);
        if (!component_calls.empty()) {
            out << ",\"component_calls\":[";
            for (std::size_t index = 0; index < component_calls.size(); ++index) {
                if (index) out << ',';
                out << "{\"name\":"; d::pc::detail::string(out, component_calls[index].name);
                out << ",\"line\":" << component_calls[index].at.line << ",\"column\":" << component_calls[index].at.column << '}';
            }
            out << ']';
        }
        out << "}\n#line " << at.line << ' ' << directive_quote(program.file) << '\n' << code << "\n#line @gui-reset@\n";
    }
    std::string expression(const d::Expr& value, const std::string& env) {
        using Kind = d::Expr::Kind;
        if (value.kind == Kind::literal) return std::visit([](const auto& item) -> std::string {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, std::string>) return "pc::Value{std::string(" + quote(item) + ")}";
            else if constexpr (std::is_same_v<T, bool>) return item ? "pc::Value{true}" : "pc::Value{false}";
            else if constexpr (std::is_same_v<T, std::monostate>) return "pc::Value{}";
            else return "pc::Value{std::int64_t{" + std::to_string(item) + "}}";
        }, value.value);
        if (value.kind == Kind::name) return "aot::lookup(" + env + ", output.file," + location(value.at) + "," + quote(value.name) + ")";
        auto first = expression(value.args[0], env);
        if (value.kind == Kind::negate) return "pc::Value{!std::get<bool>(" + first + ")}";
        if (value.kind == Kind::binary) return "aot::binary(output.file," + location(value.at) + "," + quote(value.name) + "," + first + "," + expression(value.args[1], env) + ")";
        if (value.name == "select") return "(std::get<bool>(" + first + ") ? " + expression(value.args[1], env) + " : " + expression(value.args[2], env) + ")";
        return "aot::" + value.name + "(" + first + ")";
    }
    void statements(const std::vector<d::Statement>& list, const std::string& env) {
        for (const auto& statement : list) {
            out << "output.step(" << location(statement.at) << ");\n";
            const auto suffix = std::to_string(next++);
            if (statement.kind == d::Statement::Kind::component) {
                const auto& component = program.components.at(statement.expression.name);
                const auto nested = "component_scope" + suffix;
                out << "{ try { auto " << nested << "=root_scope.fork();\n";
                component_calls.push_back({component.name, statement.expression.at});
                for (std::size_t index = 0; index < component.parameters.size(); ++index)
                    mapped(statement.expression.args[index].at, "component.argument." + component.parameters[index].name,
                           nested + ".bind(" + quote(component.parameters[index].name) + "," + expression(statement.expression.args[index], env) + ");");
                statements(component.body, nested);
                component_calls.pop_back();
                out << "} catch (const Diagnostic& error) { throw component_error(output.file,error," << quote(component.name) << ','
                    << location(statement.expression.at) << "); }}\n";
            } else if (statement.kind == d::Statement::Kind::conditional) {
                mapped(statement.expression.at, "condition", "if (std::get<bool>(" + expression(statement.expression, env) + ")) {");
                statements(statement.children, env); out << "}\n";
            } else if (statement.kind == d::Statement::Kind::repeat) {
                auto records = "records" + suffix, index = "index" + suffix, nested = "scope" + suffix;
                out << "{\n";
                mapped(statement.at, "repeat.collection", "const auto& " + records + " = " + env + ".records(" + quote(statement.collection) + ");");
                out << "if (" << records << ".size()>4096) aot::fail(output.file," << location(statement.at) << ",\"E_LIMIT\",\"repeat exceeds 4096 records\");\n"
                    << "for (std::size_t " << index << "=0;" << index << '<' << records << ".size();++" << index << ") { output.step(" << location(statement.at) << "); auto " << nested << '=' << env << ".fork();\n"
                    << nested << ".bind(\"index\",static_cast<std::int64_t>(" << index << "));\n"
                    << "for (const auto& [key,value]:" << records << '[' << index << "]) " << nested << ".bind(" << quote(statement.variable + ".") << "+key,value);\n";
                statements(statement.children, nested); out << "}}\n";
            } else {
                const auto& layout = statement.properties.at("layout");
                auto id = "id" + suffix, node = "node" + suffix;
                out << "{\n";
                mapped(statement.expression.at, "node.id", "auto " + id + "=std::get<std::string>(" + expression(statement.expression, env) + ");");
                out << "output.reserve(" << id << ',' << location(statement.at) << ");\n";
                std::string declaration = "pc::Node " + node + '{' + id + ',' + quote(statement.role) + ",aot::bounds(output.file," + location(layout.at) + ',' + quote(layout.name) + ",{";
                for (const auto& argument : layout.args) declaration += '{' + expression(argument, env) + ',' + location(argument.at) + "},";
                declaration += "},output.result.frame.width,output.result.frame.height),\"\",{},true};";
                mapped(layout.at, "node.layout", declaration);
                for (const auto& [key, value] : statement.properties) {
                    if (key == "on") mapped(value.at, "property.on", "output.result.events[" + id + "]=" + quote(std::get<std::string>(value.value)) + ";");
                    else if (key == "argument") mapped(value.at, "property.argument", "output.result.arguments[" + id + "]=" + expression(value, env) + ";");
                    else if (key == "value") mapped(value.at, "property.value", node + ".value=" + expression(value, env) + ";");
                    else if (key == "text") mapped(value.at, "property.text", node + ".text=std::get<std::string>(" + expression(value, env) + ");");
                    else if (key == "enabled") mapped(value.at, "property.enabled", node + ".enabled=std::get<bool>(" + expression(value, env) + ");");
                }
                if (const auto foreground = statement.properties.find("text_color"); foreground != statement.properties.end()) {
                    mapped(foreground->second.at, "property.text_color",
                           "output.finish(" + env + ",std::move(" + node + ")," + quote(std::get<std::string>(foreground->second.value)) + ");");
                    out << "}\n";
                } else {
                    out << "output.finish(" << env << ",std::move(" << node << "));}\n";
                }
            }
        }
    }
    std::string generate(const std::string& name) {
        out << "inline Interpreter::Result render_" << name << "(const Environment& env,int sequence,std::string event) {\n"
            << "aot::Output output(" << quote(program.file) << ',' << quote(program.workload) << ",env,sequence,std::move(event));\nconst EvaluationScope root_scope(env);\n";
        statements(program.statements, "root_scope"); out << "return std::move(output.result);}\n";
        return out.str();
    }
};
int main(int argc, char** argv) try {
    if (argc < 4 || std::string_view(argv[1]) != "--output") throw std::invalid_argument("usage: codegen --output header input.gui ...");
    std::string header = "// Generated native DSL functions; no AST or expected fixture frames.\n#pragma once\n#include \"aot_runtime.hpp\"\nnamespace graphics_ui::declarative_dsl::generated {\n";
    std::set<std::string> names;
    for (int index = 3; index < argc; ++index) {
        std::filesystem::path path(argv[index]); auto name = path.stem().string();
        if (name.empty() || !std::all_of(name.begin(), name.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; }) || !names.insert(name).second)
            throw std::invalid_argument("invalid/duplicate generated function name");
        std::ifstream input(path, std::ios::binary);
        if (!input) throw std::runtime_error("cannot read DSL input");
        std::string source((std::istreambuf_iterator<char>(input)), {});
        auto parsed = d::Parser(source, path.filename().string()).parse();
        auto env = parsed.workload == "settings" ? d::settings_environment() : parsed.workload == "dashboard" ? d::dashboard_environment()
            : parsed.workload == "scope_boundary" ? d::boundary_environment() : parsed.workload == "empty_schema" ? d::empty_schema_environment()
#ifdef GUI_DSL_LOCAL_STATE
            : parsed.workload == "local_state" ? d::local_state_environment()
#endif
#ifdef GUI_DSL_NESTED_STATE
            : parsed.workload == "nested_state" ? d::nested::environment()
#endif
            : throw std::invalid_argument("unknown DSL workload");
        auto actions = parsed.workload == "settings" ? d::settings_actions() : parsed.workload == "scope_boundary" ? d::boundary_actions()
            : parsed.workload == "empty_schema" ? d::empty_schema_actions()
#ifdef GUI_DSL_LOCAL_STATE
            : parsed.workload == "local_state" ? d::local_state_actions()
#endif
#ifdef GUI_DSL_NESTED_STATE
            : parsed.workload == "nested_state" ? d::nested::actions()
#endif
            : d::dashboard_actions();
        auto schema = parsed.workload == "empty_schema" ? d::empty_schema_declaration()
#ifdef GUI_DSL_LOCAL_STATE
            : parsed.workload == "local_state" ? d::local_state_declaration()
#endif
#ifdef GUI_DSL_NESTED_STATE
            : parsed.workload == "nested_state" ? d::nested::declaration()
#endif
            : d::schema_of(env);
        d::validate_schema(schema, parsed.file); d::validate_environment(env, schema, parsed.file);
        d::Checker(parsed, actions).program(schema);
        header += Emitter{parsed, {}, 0}.generate(name);
        header += compiled_metadata(parsed, schema, actions, name);
    }
    header += "}\n";
    std::filesystem::path output(argv[2]);
    std::istringstream lines(header);
    std::string line, resolved;
    int physical_line = 1;
    while (std::getline(lines, line)) {
        if (line == "#line @gui-reset@") line = "#line " + std::to_string(physical_line + 1) + " " + directive_quote(output.filename().string());
        resolved += line + '\n'; ++physical_line;
    }
    header = std::move(resolved);
    std::ifstream old(output, std::ios::binary); std::string previous((std::istreambuf_iterator<char>(old)), {});
    if (previous != header) {
        std::filesystem::create_directories(output.parent_path());
        std::ofstream stream(output, std::ios::binary | std::ios::trunc); stream << header;
        if (!stream) throw std::runtime_error("cannot write generated DSL header");
    }
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
