// 12. C++ App (순수 C++23 ComponentTree + StateStore 트랜잭션 상태 갱신)
#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/state_store.hpp>
#include <iostream>
#include <span>

using namespace graphics_ui::core;

int main() {
    auto tree = ComponentTree::create();
    if (!tree) return 1;
    auto store = StateStore::create(**tree);
    if (!store) return 2;
    auto count_field = (*store)->define(StateValue{std::int64_t{0}});
    if (!count_field) return 3;
    StateWrite write{*count_field, StateValue{std::int64_t{42}}};
    if (!(*store)->transact(std::span<const StateWrite>(&write, 1))) return 4;
    auto val = (*store)->read(*count_field);
    if (!val || std::get<std::int64_t>(*val) != 42) return 5;
    std::cout << "EX12_CPP_APP_PASS count=42\n";
    return 0;
}
