// Generated native DSL functions; no AST or expected fixture frames.
#pragma once
#include "aot_runtime.hpp"
namespace graphics_ui::declarative_dsl::generated {
inline Interpreter::Result render_probe_view(const Environment& env,int sequence,std::string event) {
aot::Output output("\160\162\157\142\145\137\166\151\145\167\056\147\165\151","\163\145\164\164\151\156\147\163",env,sequence,std::move(event));
{
// gui-map {"source_file":"probe_view.gui","source_line":2,"source_column":9,"context":"node.id"}
#line 2 "probe_view.gui"
auto id0=std::get<std::string>(pc::Value{std::string("\160\162\157\142\145")});
#line 12 "generated_probe.hpp"
output.reserve(id0,Location{2,3});
// gui-map {"source_file":"probe_view.gui","source_line":3,"source_column":13,"context":"node.layout"}
#line 3 "probe_view.gui"
pc::Node node0{id0,"\154\141\142\145\154",aot::bounds(output.file,Location{3,13},"\146\151\154\154",{},output.result.frame.width,output.result.frame.height),"",{},true};
#line 17 "generated_probe.hpp"
// gui-map {"source_file":"probe_view.gui","source_line":4,"source_column":11,"context":"property.text"}
#line 4 "probe_view.gui"
node0.text=std::get<std::string>(aot::lookup(env, output.file,Location{4,11},"\165\163\145\162\156\141\155\145"));
#line 21 "generated_probe.hpp"
output.finish(env,std::move(node0));}
return std::move(output.result);}
}
