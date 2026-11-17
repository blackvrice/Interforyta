#include "nested_state_input.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main() try {
    const auto tree=nested_input::initial_tree();const auto events=nested_input::events();
    check(tree.size()==2&&tree[0].type=="Panel"&&tree[0].children[0].children[0].initial==1,"Nested domain initial tree differs");
    check(events.size()==40&&events.front().event=="initial"&&events.back().event=="final_destroy","Nested domain event order differs");
    std::size_t actions=0;bool boundary=false,unicode=false,atomic=false,renderless=false;
    for(const auto& event:events){actions+=event.actions.size();
        if(event.event=="counter_boundary")boundary=event.actions[0].updates[0].number==std::numeric_limits<std::int64_t>::max();
        if(event.event=="structured_keys")unicode=event.actions[0].updates[1].node.children[1].key=="한:글/키";
        if(event.event=="atomic_presence_cycle")atomic=event.actions[0].updates.size()==2&&!event.actions[0].updates[0].flag&&event.actions[0].updates[1].flag;
        if(event.event=="renderless_presence_cycle")renderless=event.actions.size()==3&&event.actions[0].updates.size()==1&&event.actions[1].updates.size()==1;
    }
    check(actions==76&&boundary&&unicode&&atomic&&renderless&&nested_input::protocol_sha256.size()==64,"Nested domain-only generation differs");
    std::cout<<"Nested domain-only C++ inputs: 40 checkpoints/76 actions, UTF-8 paths, int64 boundary and transaction grouping passed; no native nested candidate executed; protocol_sha256="<<nested_input::protocol_sha256<<'\n';
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
