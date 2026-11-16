#include "dynamic_list.hpp"
#include <iostream>
#include <type_traits>
namespace d = graphics_ui::declarative_dsl;
namespace pc = graphics_ui::prototype_contract;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)
int main() try {
    static_assert(!std::is_copy_constructible_v<d::EvaluationScope>);
    static_assert(!std::is_constructible_v<d::EvaluationScope, d::Environment&&>);
    auto env = d::dashboard_environment();
    const d::EvaluationScope root(env);
    auto first = root.fork(); first.bind("index", std::int64_t(10)); first.bind("amount", std::int64_t(24));
    auto nested = first.fork(); nested.bind("amount", std::int64_t(99));
    CHECK(std::get<std::int64_t>(*first.find("amount")) == 24 && std::get<std::int64_t>(*nested.find("amount")) == 99);
    CHECK(std::get<std::int64_t>(*nested.find("index")) == 10 && root.find("amount") == nullptr);
    auto component = root.fork(); CHECK(component.find("index") == nullptr && component.find("amount") == nullptr);
    CHECK(component.find("width") && !env.values.contains("amount"));
    CHECK(&root.records("cards") == &env.collections.at("cards"));
    CHECK(&first.records("cards") == &env.collections.at("cards"));
    std::cout << "passed: shared collections, isolated locals, component root scope and borrowed lifetime boundary\n";
    std::optional<d::Session::Handle> expired; pc::Frame retained;
    {
        d::DynamicList list; retained = list.frame(0, "initial");
        expired = list.handle("dynamic.increment.projects"); CHECK(expired->send());
        auto updated = list.frame(1, "updated");
        CHECK(std::get<std::int64_t>(retained.nodes[2].value) == 12 && std::get<std::int64_t>(updated.nodes[2].value) == 13);
        list.mutate(dynamic_input::Event{"clear", "clear", {}, {}, {}, 0, 0});
        auto empty = list.frame(2, "empty"); CHECK(empty.nodes.size() == 2 && retained.nodes[2].text == "Projects: 12");
    }
    CHECK(!expired->send() && retained.nodes[2].text == "Projects: 12");
    std::cout << "passed: snapshot/argument ownership across model replacement, clear and owner teardown\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
