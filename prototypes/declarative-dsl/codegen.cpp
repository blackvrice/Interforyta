#include "app.hpp"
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
struct Emitter {
    const d::Program& program;
    std::ostringstream out;
    int next{};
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
            const auto suffix = std::to_string(next++);
            if (statement.kind == d::Statement::Kind::conditional) {
                out << "if (std::get<bool>(" << expression(statement.expression, env) << ")) {\n";
                statements(statement.children, env); out << "}\n";
            } else if (statement.kind == d::Statement::Kind::repeat) {
                auto records = "records" + suffix, index = "index" + suffix, nested = "scope" + suffix;
                out << "{ const auto& " << records << " = " << env << ".collections.at(" << quote(statement.collection) << ");\n"
                    << "if (" << records << ".size()>4096) aot::fail(output.file," << location(statement.at) << ",\"E_LIMIT\",\"repeat exceeds 4096 records\");\n"
                    << "for (std::size_t " << index << "=0;" << index << '<' << records << ".size();++" << index << ") { auto " << nested << '=' << env << ";\n"
                    << nested << ".values[\"index\"]=static_cast<std::int64_t>(" << index << ");\n"
                    << "for (const auto& [key,value]:" << records << '[' << index << "]) " << nested << ".values[" << quote(statement.variable + ".") << "+key]=value;\n";
                statements(statement.children, nested); out << "}}\n";
            } else {
                const auto& layout = statement.properties.at("layout");
                auto id = "id" + suffix, node = "node" + suffix;
                out << "{ auto " << id << "=std::get<std::string>(" << expression(statement.expression, env) << ");\n"
                    << "output.reserve(" << id << ',' << location(statement.at) << ");\n"
                    << "pc::Node " << node << '{' << id << ',' << quote(statement.role) << ",aot::bounds(output.file," << location(layout.at) << ',' << quote(layout.name) << ",{";
                for (const auto& argument : layout.args) out << '{' << expression(argument, env) << ',' << location(argument.at) << "},";
                out << "},output.result.frame.width,output.result.frame.height),\"\",{},true};\n";
                for (const auto& [key, value] : statement.properties) {
                    if (key == "on") out << "output.result.events[" << id << "]=" << quote(std::get<std::string>(value.value)) << ";\n";
                    else if (key == "value") out << node << ".value=" << expression(value, env) << ";\n";
                    else if (key == "text") out << node << ".text=std::get<std::string>(" << expression(value, env) << ");\n";
                    else if (key == "enabled") out << node << ".enabled=std::get<bool>(" << expression(value, env) << ");\n";
                }
                out << "output.finish(" << env << ",std::move(" << node << "));}\n";
            }
        }
    }
    std::string generate(const std::string& name) {
        out << "inline Interpreter::Result render_" << name << "(const Environment& env,int sequence,std::string event) {\n"
            << "aot::Output output(" << quote(program.file) << ',' << quote(program.workload) << ",env,sequence,std::move(event));\n";
        statements(program.statements, "env"); out << "return std::move(output.result);}\n";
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
        auto env = parsed.workload == "settings" ? d::settings_environment() : parsed.workload == "dashboard" ? d::dashboard_environment() : throw std::invalid_argument("unknown DSL workload");
        auto actions = parsed.workload == "settings" ? d::settings_actions() : d::dashboard_actions();
        d::Checker(parsed, actions).statements(parsed.statements, d::schema_of(env));
        header += Emitter{parsed, {}, 0}.generate(name);
    }
    header += "}\n";
    std::filesystem::path output(argv[2]);
    std::ifstream old(output, std::ios::binary); std::string previous((std::istreambuf_iterator<char>(old)), {});
    if (previous != header) {
        std::filesystem::create_directories(output.parent_path());
        std::ofstream stream(output, std::ios::binary | std::ios::trunc); stream << header;
        if (!stream) throw std::runtime_error("cannot write generated DSL header");
    }
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
