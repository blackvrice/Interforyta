#include <graphics-ui/research/runtime_components.hpp>
#include "runtime_components_fixture.hpp"
#include <iostream>
#include <stdexcept>
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);} while(false)
template<class E, class F> void rejects(F&& action) {
    bool caught=false;
    try{action();}catch(const E&){caught=true;}
    CHECK(caught);
}
int main() try {
    using graphics_ui::research::ComponentWorkload;
    for(int count:component_fixture::counts){
        ComponentWorkload model(count,component_fixture::wide_width,component_fixture::grid);
        CHECK(model.size()==static_cast<std::size_t>(count));CHECK(model.columns()==4);
        CHECK(model.content_height()==20.0+(count/4)*84.0);
        for(int i=0;i<count;++i){
            const auto item=model.probe(i);
            CHECK(item.id==static_cast<std::size_t>(i));CHECK(item.version==0);
            CHECK(item.label=="Item "+std::to_string(i));CHECK(item.width==335);CHECK(item.height==64);
            CHECK(item.x==20.0+(i%4)*355.0);CHECK(item.y==20.0+(i/4)*84.0);
        }
        model.resize(component_fixture::narrow_width);
        CHECK(model.columns()==2);CHECK(model.content_height()==20.0+(count/2)*84.0);
        for(int i=0;i<count;++i){
            const auto item=model.probe(i);
            CHECK(item.width==370);CHECK(item.x==20.0+(i%2)*390.0);CHECK(item.y==20.0+(i/2)*84.0);
            CHECK(item.x+item.width<=780);
        }
        const std::size_t target=count/2;
        const auto before=model.probe(target);
        model.update(target,7);
        CHECK(model.probe(target).version==7);CHECK(model.probe(target).label=="Updated Item "+std::to_string(target)+" #7");
        CHECK(before.version==0);CHECK(model.probe(0).version==0);
        rejects<std::invalid_argument>([&]{model.update(0,7);});
        rejects<std::invalid_argument>([&]{model.update(0,0);});
        rejects<std::out_of_range>([&]{model.update(count,8);});
        rejects<std::out_of_range>([&]{(void)model.probe(count);});
        rejects<std::invalid_argument>([&]{model.resize(40);});CHECK(model.probe(0).width==370);
        model.update(0,8);model.resize(component_fixture::wide_width);
        CHECK(model.probe(0).version==8);CHECK(model.probe(target).version==7);CHECK(model.probe(0).width==335);
        model.destroy();CHECK(model.size()==0);CHECK(model.columns()==0);CHECK(model.content_height()==0);
        rejects<std::logic_error>([&]{(void)model.probe(0);});
        rejects<std::logic_error>([&]{model.update(0,9);});
        rejects<std::logic_error>([&]{model.resize(1440);});
    }
    rejects<std::invalid_argument>([]{ComponentWorkload m(0,1440,component_fixture::grid);});
    rejects<std::invalid_argument>([]{ComponentWorkload m(10001,1440,component_fixture::grid);});
    rejects<std::invalid_argument>([]{auto spec=component_fixture::grid;spec.wide_columns=0;ComponentWorkload m(100,1440,spec);});
    std::cout<<"R4 domain create/layout/state/destroy contracts passed; no GUI or runtime samples\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
