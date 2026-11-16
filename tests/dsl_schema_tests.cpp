#include "empty_schema.hpp"
#include "dynamic_list.hpp"
#include "generated_renderers.hpp"
#include <fstream>
#include <iostream>
namespace d = graphics_ui::declarative_dsl;
namespace pc = graphics_ui::prototype_contract;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)
template<class F> void rejected(F operation, std::string_view message) {
    bool caught = false;
    try { operation(); } catch (const d::Diagnostic& error) { caught = error.code == "E_TYPE" && error.message.find(message) != std::string::npos; }
    CHECK(caught);
}
int main() try {
    std::ifstream input(GUI_SCHEMA_SOURCE_PATH, std::ios::binary); CHECK(input.good());
    std::string source((std::istreambuf_iterator<char>(input)), {});
    const auto declaration = d::empty_schema_declaration();
    for (bool native : {false, true}) {
        auto make = [&](d::Environment env, d::Schema schema) {
            return native ? d::Session("empty_schema.gui", "empty_schema", std::move(env), std::move(schema), d::empty_schema_actions(), d::generated::render_empty_schema)
                          : d::Session(source, "empty_schema.gui", std::move(env), std::move(schema), d::empty_schema_actions());
        };
        auto env = d::empty_schema_environment(); auto session = make(env, declaration); CHECK(session.frame(0, "empty").nodes.size() == 1);
        auto missing = env; missing.collections.erase("tags"); rejected([&] { (void)make(missing, declaration); }, "collections.tags: missing collection");
        auto extra = env; extra.collections["extra"] = {}; rejected([&] { (void)make(extra, declaration); }, "collections.extra: undeclared collection");
        auto wrong = env; wrong.values["width"] = true; rejected([&] { (void)make(wrong, declaration); }, "values.width: expected int");
        auto bad = declaration; bad.values["width"] = static_cast<d::Type>(999); rejected([&] { (void)make(env, bad); }, "invalid schema declaration");
        bad = declaration; bad.collections["entries"][""] = d::Type::string; rejected([&] { (void)make(env, bad); }, "invalid schema declaration");
        auto bad_row = env; bad_row.collections["entries"].push_back({{"id", std::string("one")}, {"title", std::string("One")}, {"value", true}});
        rejected([&] { (void)make(bad_row, declaration); }, "collections.entries[0].value: expected int");
        auto caller_schema = declaration; auto owned = make(env, caller_schema); caller_schema.collections.clear();
        owned.act("load_entries"); CHECK(owned.frame(0, "loaded").nodes.size() == 5);
        auto moved = std::move(owned); moved.act("clear_all"); CHECK(moved.frame(1, "empty").nodes.size() == 1);
    }
    auto bad_decl = declaration; bad_decl.collections["entries"]["value"] = d::Type::string;
    rejected([&] { (void)d::Session(source, "empty_schema.gui", d::empty_schema_environment(), bad_decl, d::empty_schema_actions()); }, "component argument type differs");
    // Zero-field records still have a collection schema; empty field maps are valid declarations.
    d::Environment markers; markers.collections["markers"] = {d::Record{}};
    CHECK(d::schema_of(markers).collections.contains("markers"));
    auto marker_schema = d::schema_of(markers); markers.collections["markers"].clear(); d::validate_schema(marker_schema, "markers.gui"); d::validate_environment(markers, marker_schema, "markers.gui");
    d::DynamicList empty_dynamic(std::vector<dynamic_input::Card>{}); CHECK(empty_dynamic.frame(0, "empty").nodes.size() == 2);
    d::Session compiled_dynamic(d::generated::compiled_dynamic_list(), d::dynamic_environment({}), d::dynamic_actions());
    CHECK(compiled_dynamic.frame(0, "empty").nodes.size() == 2);
    std::cout << "passed: explicit empty AST/AOT, malformed declarations/models, typed AST compilation, schema ownership/move and zero-field records\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
