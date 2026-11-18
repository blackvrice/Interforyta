// Generated native DSL functions; no AST or expected fixture frames.
#pragma once
#include "aot_runtime.hpp"
namespace graphics_ui::declarative_dsl::generated {
inline Interpreter::Result render_settings(const Environment& env,int sequence,std::string event) {
aot::Output output("\163\145\164\164\151\156\147\163\056\147\165\151","\163\145\164\164\151\156\147\163",env,sequence,std::move(event));
const EvaluationScope root_scope(env);
output.step(Location{2,3});
{
// gui-map {"source_file":"settings.gui","source_line":2,"source_column":10,"context":"node.id"}
#line 2 "settings.gui"
auto id0=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\162\157\157\164")});
#line 14 "generated_renderers.hpp"
output.reserve(id0,Location{2,3});
// gui-map {"source_file":"settings.gui","source_line":2,"source_column":36,"context":"node.layout"}
#line 2 "settings.gui"
pc::Node node0{id0,"\143\141\156\166\141\163",aot::bounds(output.file,Location{2,36},"\146\151\154\154",{},output.result.frame.width,output.result.frame.height),"",{},true};
#line 19 "generated_renderers.hpp"
output.finish(root_scope,std::move(node0));}
output.step(Location{3,3});
{
// gui-map {"source_file":"settings.gui","source_line":3,"source_column":9,"context":"node.id"}
#line 3 "settings.gui"
auto id1=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\164\151\164\154\145")});
#line 26 "generated_renderers.hpp"
output.reserve(id1,Location{3,3});
// gui-map {"source_file":"settings.gui","source_line":3,"source_column":36,"context":"node.layout"}
#line 3 "settings.gui"
pc::Node node1{id1,"\154\141\142\145\154",aot::bounds(output.file,Location{3,36},"\163\164\162\145\164\143\150",{{aot::lookup(root_scope, output.file,Location{3,44},"\155\141\162\147\151\156"),Location{3,44}},{pc::Value{std::int64_t{24}},Location{3,52}},{pc::Value{std::int64_t{32}},Location{3,56}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 31 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":3,"source_column":67,"context":"property.text"}
#line 3 "settings.gui"
node1.text=std::get<std::string>(pc::Value{std::string("\123\145\164\164\151\156\147\163")});
#line 35 "generated_renderers.hpp"
output.finish(root_scope,std::move(node1));}
output.step(Location{4,3});
{
// gui-map {"source_file":"settings.gui","source_line":4,"source_column":10,"context":"node.id"}
#line 4 "settings.gui"
auto id2=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\166\157\154\165\155\145")});
#line 42 "generated_renderers.hpp"
output.reserve(id2,Location{4,3});
// gui-map {"source_file":"settings.gui","source_line":5,"source_column":13,"context":"node.layout"}
#line 5 "settings.gui"
pc::Node node2{id2,"\163\154\151\144\145\162",aot::bounds(output.file,Location{5,13},"\163\164\162\145\164\143\150",{{aot::lookup(root_scope, output.file,Location{5,21},"\155\141\162\147\151\156"),Location{5,21}},{aot::lookup(root_scope, output.file,Location{5,29},"\143\157\156\164\162\157\154\137\171"),Location{5,29}},{aot::lookup(root_scope, output.file,Location{5,40},"\143\157\156\164\162\157\154\137\150\145\151\147\150\164"),Location{5,40}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 47 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":6,"source_column":59,"context":"property.on"}
#line 6 "settings.gui"
output.result.events[id2]="\163\145\164\137\166\157\154\165\155\145";
#line 51 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":6,"source_column":22,"context":"property.text"}
#line 6 "settings.gui"
node2.text=std::get<std::string>(aot::binary(output.file,Location{6,22},"\053",pc::Value{std::string("\126\157\154\165\155\145\072\040")},aot::string(aot::lookup(root_scope, output.file,Location{6,31},"\166\157\154\165\155\145"))));
#line 55 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":6,"source_column":47,"context":"property.value"}
#line 6 "settings.gui"
node2.value=aot::lookup(root_scope, output.file,Location{6,47},"\166\157\154\165\155\145");
#line 59 "generated_renderers.hpp"
output.finish(root_scope,std::move(node2));}
output.step(Location{8,3});
{
// gui-map {"source_file":"settings.gui","source_line":8,"source_column":10,"context":"node.id"}
#line 8 "settings.gui"
auto id3=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\156\157\164\151\146\151\143\141\164\151\157\156\163")});
#line 66 "generated_renderers.hpp"
output.reserve(id3,Location{8,3});
// gui-map {"source_file":"settings.gui","source_line":9,"source_column":13,"context":"node.layout"}
#line 9 "settings.gui"
pc::Node node3{id3,"\164\157\147\147\154\145",aot::bounds(output.file,Location{9,13},"\163\164\162\145\164\143\150",{{aot::lookup(root_scope, output.file,Location{9,21},"\155\141\162\147\151\156"),Location{9,21}},{aot::binary(output.file,Location{9,39},"\053",aot::lookup(root_scope, output.file,Location{9,29},"\143\157\156\164\162\157\154\137\171"),aot::lookup(root_scope, output.file,Location{9,41},"\160\151\164\143\150")),Location{9,39}},{aot::lookup(root_scope, output.file,Location{9,48},"\143\157\156\164\162\157\154\137\150\145\151\147\150\164"),Location{9,48}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 71 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":10,"source_column":80,"context":"property.on"}
#line 10 "settings.gui"
output.result.events[id3]="\163\145\164\137\156\157\164\151\146\151\143\141\164\151\157\156\163";
#line 75 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":10,"source_column":29,"context":"property.text"}
#line 10 "settings.gui"
node3.text=std::get<std::string>(aot::binary(output.file,Location{10,29},"\053",pc::Value{std::string("\116\157\164\151\146\151\143\141\164\151\157\156\163\072\040")},aot::string(aot::lookup(root_scope, output.file,Location{10,38},"\156\157\164\151\146\151\143\141\164\151\157\156\163"))));
#line 79 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":10,"source_column":61,"context":"property.value"}
#line 10 "settings.gui"
node3.value=aot::lookup(root_scope, output.file,Location{10,61},"\156\157\164\151\146\151\143\141\164\151\157\156\163");
#line 83 "generated_renderers.hpp"
output.finish(root_scope,std::move(node3));}
output.step(Location{12,3});
{
// gui-map {"source_file":"settings.gui","source_line":12,"source_column":9,"context":"node.id"}
#line 12 "settings.gui"
auto id4=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\154\141\156\147\165\141\147\145")});
#line 90 "generated_renderers.hpp"
output.reserve(id4,Location{12,3});
// gui-map {"source_file":"settings.gui","source_line":13,"source_column":13,"context":"node.layout"}
#line 13 "settings.gui"
pc::Node node4{id4,"\143\157\155\142\157",aot::bounds(output.file,Location{13,13},"\163\164\162\145\164\143\150",{{aot::lookup(root_scope, output.file,Location{13,21},"\155\141\162\147\151\156"),Location{13,21}},{aot::binary(output.file,Location{13,39},"\053",aot::lookup(root_scope, output.file,Location{13,29},"\143\157\156\164\162\157\154\137\171"),aot::binary(output.file,Location{13,47},"\052",aot::lookup(root_scope, output.file,Location{13,41},"\160\151\164\143\150"),pc::Value{std::int64_t{2}})),Location{13,39}},{aot::lookup(root_scope, output.file,Location{13,52},"\143\157\156\164\162\157\154\137\150\145\151\147\150\164"),Location{13,52}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 95 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":14,"source_column":57,"context":"property.on"}
#line 14 "settings.gui"
output.result.events[id4]="\163\145\164\137\154\141\156\147\165\141\147\145";
#line 99 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":14,"source_column":24,"context":"property.text"}
#line 14 "settings.gui"
node4.text=std::get<std::string>(aot::binary(output.file,Location{14,24},"\053",pc::Value{std::string("\114\141\156\147\165\141\147\145\072\040")},aot::lookup(root_scope, output.file,Location{14,26},"\154\141\156\147\165\141\147\145")));
#line 103 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":14,"source_column":43,"context":"property.value"}
#line 14 "settings.gui"
node4.value=aot::lookup(root_scope, output.file,Location{14,43},"\154\141\156\147\165\141\147\145");
#line 107 "generated_renderers.hpp"
output.finish(root_scope,std::move(node4));}
output.step(Location{16,3});
{
// gui-map {"source_file":"settings.gui","source_line":16,"source_column":9,"context":"node.id"}
#line 16 "settings.gui"
auto id5=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\165\163\145\162\156\141\155\145")});
#line 114 "generated_renderers.hpp"
output.reserve(id5,Location{16,3});
// gui-map {"source_file":"settings.gui","source_line":17,"source_column":13,"context":"node.layout"}
#line 17 "settings.gui"
pc::Node node5{id5,"\151\156\160\165\164",aot::bounds(output.file,Location{17,13},"\163\164\162\145\164\143\150",{{aot::lookup(root_scope, output.file,Location{17,21},"\155\141\162\147\151\156"),Location{17,21}},{aot::binary(output.file,Location{17,39},"\053",aot::lookup(root_scope, output.file,Location{17,29},"\143\157\156\164\162\157\154\137\171"),aot::binary(output.file,Location{17,47},"\052",aot::lookup(root_scope, output.file,Location{17,41},"\160\151\164\143\150"),pc::Value{std::int64_t{3}})),Location{17,39}},{aot::lookup(root_scope, output.file,Location{17,52},"\143\157\156\164\162\157\154\137\150\145\151\147\150\164"),Location{17,52}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 119 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":18,"source_column":57,"context":"property.on"}
#line 18 "settings.gui"
output.result.events[id5]="\163\145\164\137\165\163\145\162\156\141\155\145";
#line 123 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":18,"source_column":24,"context":"property.text"}
#line 18 "settings.gui"
node5.text=std::get<std::string>(aot::binary(output.file,Location{18,24},"\053",pc::Value{std::string("\125\163\145\162\156\141\155\145\072\040")},aot::lookup(root_scope, output.file,Location{18,26},"\165\163\145\162\156\141\155\145")));
#line 127 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":18,"source_column":43,"context":"property.value"}
#line 18 "settings.gui"
node5.value=aot::lookup(root_scope, output.file,Location{18,43},"\165\163\145\162\156\141\155\145");
#line 131 "generated_renderers.hpp"
output.finish(root_scope,std::move(node5));}
output.step(Location{20,3});
{
// gui-map {"source_file":"settings.gui","source_line":20,"source_column":10,"context":"node.id"}
#line 20 "settings.gui"
auto id6=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\144\141\162\153")});
#line 138 "generated_renderers.hpp"
output.reserve(id6,Location{20,3});
// gui-map {"source_file":"settings.gui","source_line":21,"source_column":13,"context":"node.layout"}
#line 21 "settings.gui"
pc::Node node6{id6,"\164\157\147\147\154\145",aot::bounds(output.file,Location{21,13},"\163\164\162\145\164\143\150",{{aot::lookup(root_scope, output.file,Location{21,21},"\155\141\162\147\151\156"),Location{21,21}},{aot::binary(output.file,Location{21,39},"\053",aot::lookup(root_scope, output.file,Location{21,29},"\143\157\156\164\162\157\154\137\171"),aot::binary(output.file,Location{21,47},"\052",aot::lookup(root_scope, output.file,Location{21,41},"\160\151\164\143\150"),pc::Value{std::int64_t{4}})),Location{21,39}},{aot::lookup(root_scope, output.file,Location{21,52},"\143\157\156\164\162\157\154\137\150\145\151\147\150\164"),Location{21,52}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 143 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":22,"source_column":59,"context":"property.on"}
#line 22 "settings.gui"
output.result.events[id6]="\163\145\164\137\144\141\162\153";
#line 147 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":22,"source_column":26,"context":"property.text"}
#line 22 "settings.gui"
node6.text=std::get<std::string>(aot::binary(output.file,Location{22,26},"\053",pc::Value{std::string("\104\141\162\153\040\164\150\145\155\145\072\040")},aot::string(aot::lookup(root_scope, output.file,Location{22,35},"\144\141\162\153"))));
#line 151 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":22,"source_column":49,"context":"property.value"}
#line 22 "settings.gui"
node6.value=aot::lookup(root_scope, output.file,Location{22,49},"\144\141\162\153");
#line 155 "generated_renderers.hpp"
output.finish(root_scope,std::move(node6));}
output.step(Location{24,3});
{
// gui-map {"source_file":"settings.gui","source_line":24,"source_column":10,"context":"node.id"}
#line 24 "settings.gui"
auto id7=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\163\141\166\145")});
#line 162 "generated_renderers.hpp"
output.reserve(id7,Location{24,3});
// gui-map {"source_file":"settings.gui","source_line":25,"source_column":13,"context":"node.layout"}
#line 25 "settings.gui"
pc::Node node7{id7,"\142\165\164\164\157\156",aot::bounds(output.file,Location{25,13},"\146\151\170\145\144",{{aot::lookup(root_scope, output.file,Location{25,19},"\155\141\162\147\151\156"),Location{25,19}},{pc::Value{std::int64_t{360}},Location{25,27}},{pc::Value{std::int64_t{160}},Location{25,32}},{pc::Value{std::int64_t{32}},Location{25,37}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 167 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":26,"source_column":33,"context":"property.enabled"}
#line 26 "settings.gui"
node7.enabled=std::get<bool>(aot::lookup(root_scope, output.file,Location{26,33},"\166\141\154\151\144"));
#line 171 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":26,"source_column":44,"context":"property.on"}
#line 26 "settings.gui"
output.result.events[id7]="\163\141\166\145";
#line 175 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":25,"source_column":48,"context":"property.text"}
#line 25 "settings.gui"
node7.text=std::get<std::string>(pc::Value{std::string("\123\141\166\145")});
#line 179 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":26,"source_column":12,"context":"property.value"}
#line 26 "settings.gui"
node7.value=aot::lookup(root_scope, output.file,Location{26,12},"\163\141\166\145\137\143\157\165\156\164");
#line 183 "generated_renderers.hpp"
output.finish(root_scope,std::move(node7));}
output.step(Location{28,3});
// gui-map {"source_file":"settings.gui","source_line":28,"source_column":8,"context":"condition"}
#line 28 "settings.gui"
if (std::get<bool>(pc::Value{!std::get<bool>(aot::lookup(root_scope, output.file,Location{28,9},"\166\141\154\151\144"))})) {
#line 189 "generated_renderers.hpp"
output.step(Location{29,5});
{
// gui-map {"source_file":"settings.gui","source_line":29,"source_column":11,"context":"node.id"}
#line 29 "settings.gui"
auto id9=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\166\141\154\151\144\141\164\151\157\156")});
#line 195 "generated_renderers.hpp"
output.reserve(id9,Location{29,5});
// gui-map {"source_file":"settings.gui","source_line":30,"source_column":15,"context":"node.layout"}
#line 30 "settings.gui"
pc::Node node9{id9,"\145\162\162\157\162",aot::bounds(output.file,Location{30,15},"\163\164\162\145\164\143\150",{{aot::lookup(root_scope, output.file,Location{30,23},"\155\141\162\147\151\156"),Location{30,23}},{pc::Value{std::int64_t{416}},Location{30,31}},{pc::Value{std::int64_t{32}},Location{30,36}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 200 "generated_renderers.hpp"
// gui-map {"source_file":"settings.gui","source_line":30,"source_column":47,"context":"property.text"}
#line 30 "settings.gui"
node9.text=std::get<std::string>(pc::Value{std::string("\125\163\145\162\156\141\155\145\040\155\165\163\164\040\143\157\156\164\141\151\156\040\061\040\164\157\040\063\062\040\143\150\141\162\141\143\164\145\162\163")});
#line 204 "generated_renderers.hpp"
output.finish(root_scope,std::move(node9));}
}
return std::move(output.result);}
inline CompiledView compiled_settings() {
Schema schema;
schema.values["\143\157\156\164\162\157\154\137\150\145\151\147\150\164"]=Type::integer;
schema.values["\143\157\156\164\162\157\154\137\171"]=Type::integer;
schema.values["\144\141\162\153"]=Type::boolean;
schema.values["\144\141\162\153\056\141\143\143\145\156\164"]=Type::string;
schema.values["\144\141\162\153\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\144\141\162\153\056\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\144\141\162\153\056\164\145\170\164"]=Type::string;
schema.values["\150\145\151\147\150\164"]=Type::integer;
schema.values["\154\141\156\147\165\141\147\145"]=Type::string;
schema.values["\154\151\147\150\164\056\141\143\143\145\156\164"]=Type::string;
schema.values["\154\151\147\150\164\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\154\151\147\150\164\056\145\162\162\157\162"]=Type::string;
schema.values["\154\151\147\150\164\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\154\151\147\150\164\056\164\145\170\164"]=Type::string;
schema.values["\155\141\162\147\151\156"]=Type::integer;
schema.values["\156\157\164\151\146\151\143\141\164\151\157\156\163"]=Type::boolean;
schema.values["\160\151\164\143\150"]=Type::integer;
schema.values["\163\141\166\145\137\143\157\165\156\164"]=Type::integer;
schema.values["\165\163\145\162\156\141\155\145"]=Type::string;
schema.values["\166\141\154\151\144"]=Type::boolean;
schema.values["\166\157\154\165\155\145"]=Type::integer;
schema.values["\167\151\144\164\150"]=Type::integer;
return CompiledView(1,"\163\145\164\164\151\156\147\163\056\147\165\151","\163\145\164\164\151\156\147\163",std::move(schema),{{"\163\141\166\145",Type::null_value},{"\163\145\164\137\144\141\162\153",Type::boolean},{"\163\145\164\137\154\141\156\147\165\141\147\145",Type::string},{"\163\145\164\137\156\157\164\151\146\151\143\141\164\151\157\156\163",Type::boolean},{"\163\145\164\137\165\163\145\162\156\141\155\145",Type::string},{"\163\145\164\137\166\157\154\165\155\145",Type::integer},},render_settings);}
inline Interpreter::Result render_dashboard(const Environment& env,int sequence,std::string event) {
aot::Output output("\144\141\163\150\142\157\141\162\144\056\147\165\151","\144\141\163\150\142\157\141\162\144",env,sequence,std::move(event));
const EvaluationScope root_scope(env);
output.step(Location{9,3});
{
// gui-map {"source_file":"dashboard.gui","source_line":9,"source_column":10,"context":"node.id"}
#line 9 "dashboard.gui"
auto id0=std::get<std::string>(pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\162\157\157\164")});
#line 242 "generated_renderers.hpp"
output.reserve(id0,Location{9,3});
// gui-map {"source_file":"dashboard.gui","source_line":9,"source_column":37,"context":"node.layout"}
#line 9 "dashboard.gui"
pc::Node node0{id0,"\143\141\156\166\141\163",aot::bounds(output.file,Location{9,37},"\146\151\154\154",{},output.result.frame.width,output.result.frame.height),"",{},true};
#line 247 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard.gui","source_line":9,"source_column":52,"context":"property.value"}
#line 9 "dashboard.gui"
node0.value=aot::lookup(root_scope, output.file,Location{9,52},"\144\141\162\153");
#line 251 "generated_renderers.hpp"
output.finish(root_scope,std::move(node0));}
output.step(Location{10,3});
{
// gui-map {"source_file":"dashboard.gui","source_line":10,"source_column":9,"context":"node.id"}
#line 10 "dashboard.gui"
auto id1=std::get<std::string>(pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\163\164\141\164\165\163")});
#line 258 "generated_renderers.hpp"
output.reserve(id1,Location{10,3});
// gui-map {"source_file":"dashboard.gui","source_line":10,"source_column":38,"context":"node.layout"}
#line 10 "dashboard.gui"
pc::Node node1{id1,"\154\141\142\145\154",aot::bounds(output.file,Location{10,38},"\163\164\162\145\164\143\150",{{aot::lookup(root_scope, output.file,Location{10,46},"\155\141\162\147\151\156"),Location{10,46}},{pc::Value{std::int64_t{24}},Location{10,54}},{pc::Value{std::int64_t{32}},Location{10,58}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 263 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard.gui","source_line":10,"source_column":69,"context":"property.text"}
#line 10 "dashboard.gui"
node1.text=std::get<std::string>(aot::title(aot::lookup(root_scope, output.file,Location{10,75},"\163\164\141\164\165\163")));
#line 267 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard.gui","source_line":10,"source_column":91,"context":"property.value"}
#line 10 "dashboard.gui"
node1.value=aot::lookup(root_scope, output.file,Location{10,91},"\163\164\141\164\165\163");
#line 271 "generated_renderers.hpp"
output.finish(root_scope,std::move(node1));}
output.step(Location{11,3});
// gui-map {"source_file":"dashboard.gui","source_line":11,"source_column":15,"context":"condition"}
#line 11 "dashboard.gui"
if (std::get<bool>(aot::binary(output.file,Location{11,15},"\075\075",aot::lookup(root_scope, output.file,Location{11,8},"\163\164\141\164\165\163"),pc::Value{std::string("\162\145\141\144\171")}))) {
#line 277 "generated_renderers.hpp"
output.step(Location{12,5});
{
// gui-map {"source_file":"dashboard.gui","source_line":12,"source_column":5,"context":"repeat.collection"}
#line 12 "dashboard.gui"
const auto& records3 = root_scope.records("\143\141\162\144\163");
#line 283 "generated_renderers.hpp"
if (records3.size()>4096) aot::fail(output.file,Location{12,5},"E_LIMIT","repeat exceeds 4096 records");
for (std::size_t index3=0;index3<records3.size();++index3) { output.step(Location{12,5}); auto scope3=root_scope.fork();
scope3.bind("index",static_cast<std::int64_t>(index3));
for (const auto& [key,value]:records3[index3]) scope3.bind("\143\141\162\144\056"+key,value);
output.step(Location{13,7});
{ try { auto component_scope4=root_scope.fork();
// gui-map {"source_file":"dashboard.gui","source_line":13,"source_column":40,"context":"component.argument.key","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 13 "dashboard.gui"
component_scope4.bind("\153\145\171",aot::binary(output.file,Location{13,40},"\053",pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\143\141\162\144\056")},aot::lookup(scope3, output.file,Location{13,42},"\143\141\162\144\056\151\144")));
#line 293 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard.gui","source_line":13,"source_column":51,"context":"component.argument.caption","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 13 "dashboard.gui"
component_scope4.bind("\143\141\160\164\151\157\156",aot::lookup(scope3, output.file,Location{13,51},"\143\141\162\144\056\164\151\164\154\145"));
#line 297 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard.gui","source_line":13,"source_column":63,"context":"component.argument.amount","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 13 "dashboard.gui"
component_scope4.bind("\141\155\157\165\156\164",aot::lookup(scope3, output.file,Location{13,63},"\143\141\162\144\056\166\141\154\165\145"));
#line 301 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard.gui","source_line":13,"source_column":75,"context":"component.argument.position","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 13 "dashboard.gui"
component_scope4.bind("\160\157\163\151\164\151\157\156",aot::lookup(scope3, output.file,Location{13,75},"\151\156\144\145\170"));
#line 305 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard.gui","source_line":13,"source_column":82,"context":"component.argument.columns","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 13 "dashboard.gui"
component_scope4.bind("\143\157\154\165\155\156\163",(std::get<bool>(aot::binary(output.file,Location{13,95},"\076\075",aot::lookup(scope3, output.file,Location{13,89},"\167\151\144\164\150"),aot::lookup(scope3, output.file,Location{13,98},"\142\162\145\141\153\160\157\151\156\164"))) ? pc::Value{std::int64_t{3}} : pc::Value{std::int64_t{1}}));
#line 309 "generated_renderers.hpp"
output.step(Location{2,3});
{
// gui-map {"source_file":"dashboard.gui","source_line":2,"source_column":10,"context":"node.id","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 2 "dashboard.gui"
auto id5=std::get<std::string>(aot::lookup(component_scope4, output.file,Location{2,10},"\153\145\171"));
#line 315 "generated_renderers.hpp"
output.reserve(id5,Location{2,3});
// gui-map {"source_file":"dashboard.gui","source_line":3,"source_column":13,"context":"node.layout","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 3 "dashboard.gui"
pc::Node node5{id5,"\155\145\164\162\151\143",aot::bounds(output.file,Location{3,13},"\147\162\151\144",{{aot::lookup(component_scope4, output.file,Location{3,18},"\160\157\163\151\164\151\157\156"),Location{3,18}},{aot::lookup(component_scope4, output.file,Location{3,28},"\143\157\154\165\155\156\163"),Location{3,28}},{aot::lookup(component_scope4, output.file,Location{3,37},"\155\141\162\147\151\156"),Location{3,37}},{aot::lookup(component_scope4, output.file,Location{3,45},"\143\141\162\144\137\164\157\160"),Location{3,45}},{aot::lookup(component_scope4, output.file,Location{3,55},"\147\141\160"),Location{3,55}},{aot::lookup(component_scope4, output.file,Location{3,60},"\143\141\162\144\137\150\145\151\147\150\164"),Location{3,60}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 320 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard.gui","source_line":4,"source_column":26,"context":"property.text","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 4 "dashboard.gui"
node5.text=std::get<std::string>(aot::binary(output.file,Location{4,26},"\053",aot::binary(output.file,Location{4,19},"\053",aot::lookup(component_scope4, output.file,Location{4,11},"\143\141\160\164\151\157\156"),pc::Value{std::string("\072\040")}),aot::string(aot::lookup(component_scope4, output.file,Location{4,35},"\141\155\157\165\156\164"))));
#line 324 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard.gui","source_line":5,"source_column":12,"context":"property.value","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 5 "dashboard.gui"
node5.value=aot::lookup(component_scope4, output.file,Location{5,12},"\141\155\157\165\156\164");
#line 328 "generated_renderers.hpp"
output.finish(component_scope4,std::move(node5));}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\115\145\164\162\151\143\103\141\162\144",Location{13,11}); }}
}}
}
output.step(Location{16,3});
// gui-map {"source_file":"dashboard.gui","source_line":16,"source_column":15,"context":"condition"}
#line 16 "dashboard.gui"
if (std::get<bool>(aot::binary(output.file,Location{16,15},"\075\075",aot::lookup(root_scope, output.file,Location{16,8},"\163\164\141\164\165\163"),pc::Value{std::string("\145\162\162\157\162")}))) {
#line 337 "generated_renderers.hpp"
output.step(Location{17,5});
{
// gui-map {"source_file":"dashboard.gui","source_line":17,"source_column":11,"context":"node.id"}
#line 17 "dashboard.gui"
auto id7=std::get<std::string>(pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\145\162\162\157\162")});
#line 343 "generated_renderers.hpp"
output.reserve(id7,Location{17,5});
// gui-map {"source_file":"dashboard.gui","source_line":17,"source_column":39,"context":"node.layout"}
#line 17 "dashboard.gui"
pc::Node node7{id7,"\145\162\162\157\162",aot::bounds(output.file,Location{17,39},"\163\164\162\145\164\143\150",{{aot::lookup(root_scope, output.file,Location{17,47},"\155\141\162\147\151\156"),Location{17,47}},{pc::Value{std::int64_t{100}},Location{17,55}},{pc::Value{std::int64_t{32}},Location{17,60}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 348 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard.gui","source_line":17,"source_column":71,"context":"property.text"}
#line 17 "dashboard.gui"
node7.text=std::get<std::string>(aot::lookup(root_scope, output.file,Location{17,71},"\143\157\156\156\145\143\164\151\157\156\137\145\162\162\157\162"));
#line 352 "generated_renderers.hpp"
output.finish(root_scope,std::move(node7));}
output.step(Location{18,5});
{
// gui-map {"source_file":"dashboard.gui","source_line":18,"source_column":12,"context":"node.id"}
#line 18 "dashboard.gui"
auto id8=std::get<std::string>(pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\162\145\164\162\171")});
#line 359 "generated_renderers.hpp"
output.reserve(id8,Location{18,5});
// gui-map {"source_file":"dashboard.gui","source_line":18,"source_column":40,"context":"node.layout"}
#line 18 "dashboard.gui"
pc::Node node8{id8,"\142\165\164\164\157\156",aot::bounds(output.file,Location{18,40},"\146\151\170\145\144",{{aot::lookup(root_scope, output.file,Location{18,46},"\155\141\162\147\151\156"),Location{18,46}},{pc::Value{std::int64_t{156}},Location{18,54}},{pc::Value{std::int64_t{160}},Location{18,59}},{pc::Value{std::int64_t{32}},Location{18,64}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 364 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard.gui","source_line":18,"source_column":88,"context":"property.on"}
#line 18 "dashboard.gui"
output.result.events[id8]="\162\145\164\162\171";
#line 368 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard.gui","source_line":18,"source_column":75,"context":"property.text"}
#line 18 "dashboard.gui"
node8.text=std::get<std::string>(pc::Value{std::string("\122\145\164\162\171")});
#line 372 "generated_renderers.hpp"
output.finish(root_scope,std::move(node8));}
}
return std::move(output.result);}
inline CompiledView compiled_dashboard() {
Schema schema;
schema.values["\142\162\145\141\153\160\157\151\156\164"]=Type::integer;
schema.values["\143\141\162\144\137\150\145\151\147\150\164"]=Type::integer;
schema.values["\143\141\162\144\137\164\157\160"]=Type::integer;
schema.values["\143\157\156\156\145\143\164\151\157\156\137\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153"]=Type::boolean;
schema.values["\144\141\162\153\056\141\143\143\145\156\164"]=Type::string;
schema.values["\144\141\162\153\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\144\141\162\153\056\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\144\141\162\153\056\164\145\170\164"]=Type::string;
schema.values["\147\141\160"]=Type::integer;
schema.values["\150\145\151\147\150\164"]=Type::integer;
schema.values["\154\151\147\150\164\056\141\143\143\145\156\164"]=Type::string;
schema.values["\154\151\147\150\164\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\154\151\147\150\164\056\145\162\162\157\162"]=Type::string;
schema.values["\154\151\147\150\164\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\154\151\147\150\164\056\164\145\170\164"]=Type::string;
schema.values["\155\141\162\147\151\156"]=Type::integer;
schema.values["\156\141\162\162\157\167\137\143\157\154\165\155\156\163"]=Type::integer;
schema.values["\163\164\141\164\165\163"]=Type::string;
schema.values["\167\151\144\145\137\143\157\154\165\155\156\163"]=Type::integer;
schema.values["\167\151\144\164\150"]=Type::integer;
schema.collections["\143\141\162\144\163"]={{"\151\144",Type::string},{"\164\151\164\154\145",Type::string},{"\166\141\154\165\145",Type::integer},};
return CompiledView(1,"\144\141\163\150\142\157\141\162\144\056\147\165\151","\144\141\163\150\142\157\141\162\144",std::move(schema),{{"\162\145\164\162\171",Type::null_value},},render_dashboard);}
inline Interpreter::Result render_dashboard_change(const Environment& env,int sequence,std::string event) {
aot::Output output("\144\141\163\150\142\157\141\162\144\137\143\150\141\156\147\145\056\147\165\151","\144\141\163\150\142\157\141\162\144",env,sequence,std::move(event));
const EvaluationScope root_scope(env);
output.step(Location{9,3});
{
// gui-map {"source_file":"dashboard_change.gui","source_line":9,"source_column":10,"context":"node.id"}
#line 9 "dashboard_change.gui"
auto id0=std::get<std::string>(pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\162\157\157\164")});
#line 410 "generated_renderers.hpp"
output.reserve(id0,Location{9,3});
// gui-map {"source_file":"dashboard_change.gui","source_line":9,"source_column":37,"context":"node.layout"}
#line 9 "dashboard_change.gui"
pc::Node node0{id0,"\143\141\156\166\141\163",aot::bounds(output.file,Location{9,37},"\146\151\154\154",{},output.result.frame.width,output.result.frame.height),"",{},true};
#line 415 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":9,"source_column":52,"context":"property.value"}
#line 9 "dashboard_change.gui"
node0.value=aot::lookup(root_scope, output.file,Location{9,52},"\144\141\162\153");
#line 419 "generated_renderers.hpp"
output.finish(root_scope,std::move(node0));}
output.step(Location{10,3});
{
// gui-map {"source_file":"dashboard_change.gui","source_line":10,"source_column":9,"context":"node.id"}
#line 10 "dashboard_change.gui"
auto id1=std::get<std::string>(pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\163\164\141\164\165\163")});
#line 426 "generated_renderers.hpp"
output.reserve(id1,Location{10,3});
// gui-map {"source_file":"dashboard_change.gui","source_line":10,"source_column":38,"context":"node.layout"}
#line 10 "dashboard_change.gui"
pc::Node node1{id1,"\154\141\142\145\154",aot::bounds(output.file,Location{10,38},"\163\164\162\145\164\143\150",{{aot::lookup(root_scope, output.file,Location{10,46},"\155\141\162\147\151\156"),Location{10,46}},{pc::Value{std::int64_t{24}},Location{10,54}},{pc::Value{std::int64_t{32}},Location{10,58}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 431 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":10,"source_column":69,"context":"property.text"}
#line 10 "dashboard_change.gui"
node1.text=std::get<std::string>(aot::title(aot::lookup(root_scope, output.file,Location{10,75},"\163\164\141\164\165\163")));
#line 435 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":10,"source_column":91,"context":"property.value"}
#line 10 "dashboard_change.gui"
node1.value=aot::lookup(root_scope, output.file,Location{10,91},"\163\164\141\164\165\163");
#line 439 "generated_renderers.hpp"
output.finish(root_scope,std::move(node1));}
output.step(Location{11,3});
// gui-map {"source_file":"dashboard_change.gui","source_line":11,"source_column":15,"context":"condition"}
#line 11 "dashboard_change.gui"
if (std::get<bool>(aot::binary(output.file,Location{11,15},"\075\075",aot::lookup(root_scope, output.file,Location{11,8},"\163\164\141\164\165\163"),pc::Value{std::string("\162\145\141\144\171")}))) {
#line 445 "generated_renderers.hpp"
output.step(Location{12,5});
{
// gui-map {"source_file":"dashboard_change.gui","source_line":12,"source_column":5,"context":"repeat.collection"}
#line 12 "dashboard_change.gui"
const auto& records3 = root_scope.records("\143\141\162\144\163");
#line 451 "generated_renderers.hpp"
if (records3.size()>4096) aot::fail(output.file,Location{12,5},"E_LIMIT","repeat exceeds 4096 records");
for (std::size_t index3=0;index3<records3.size();++index3) { output.step(Location{12,5}); auto scope3=root_scope.fork();
scope3.bind("index",static_cast<std::int64_t>(index3));
for (const auto& [key,value]:records3[index3]) scope3.bind("\143\141\162\144\056"+key,value);
output.step(Location{13,7});
{ try { auto component_scope4=root_scope.fork();
// gui-map {"source_file":"dashboard_change.gui","source_line":13,"source_column":40,"context":"component.argument.key","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 13 "dashboard_change.gui"
component_scope4.bind("\153\145\171",aot::binary(output.file,Location{13,40},"\053",pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\143\141\162\144\056")},aot::lookup(scope3, output.file,Location{13,42},"\143\141\162\144\056\151\144")));
#line 461 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":13,"source_column":51,"context":"component.argument.caption","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 13 "dashboard_change.gui"
component_scope4.bind("\143\141\160\164\151\157\156",aot::lookup(scope3, output.file,Location{13,51},"\143\141\162\144\056\164\151\164\154\145"));
#line 465 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":13,"source_column":63,"context":"component.argument.amount","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 13 "dashboard_change.gui"
component_scope4.bind("\141\155\157\165\156\164",aot::lookup(scope3, output.file,Location{13,63},"\143\141\162\144\056\166\141\154\165\145"));
#line 469 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":13,"source_column":75,"context":"component.argument.position","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 13 "dashboard_change.gui"
component_scope4.bind("\160\157\163\151\164\151\157\156",aot::lookup(scope3, output.file,Location{13,75},"\151\156\144\145\170"));
#line 473 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":13,"source_column":82,"context":"component.argument.columns","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 13 "dashboard_change.gui"
component_scope4.bind("\143\157\154\165\155\156\163",(std::get<bool>(aot::binary(output.file,Location{13,95},"\076\075",aot::lookup(scope3, output.file,Location{13,89},"\167\151\144\164\150"),aot::lookup(scope3, output.file,Location{13,98},"\142\162\145\141\153\160\157\151\156\164"))) ? aot::lookup(scope3, output.file,Location{13,110},"\167\151\144\145\137\143\157\154\165\155\156\163") : aot::lookup(scope3, output.file,Location{13,124},"\156\141\162\162\157\167\137\143\157\154\165\155\156\163")));
#line 477 "generated_renderers.hpp"
output.step(Location{2,3});
{
// gui-map {"source_file":"dashboard_change.gui","source_line":2,"source_column":10,"context":"node.id","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 2 "dashboard_change.gui"
auto id5=std::get<std::string>(aot::lookup(component_scope4, output.file,Location{2,10},"\153\145\171"));
#line 483 "generated_renderers.hpp"
output.reserve(id5,Location{2,3});
// gui-map {"source_file":"dashboard_change.gui","source_line":3,"source_column":13,"context":"node.layout","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 3 "dashboard_change.gui"
pc::Node node5{id5,"\155\145\164\162\151\143",aot::bounds(output.file,Location{3,13},"\147\162\151\144",{{aot::lookup(component_scope4, output.file,Location{3,18},"\160\157\163\151\164\151\157\156"),Location{3,18}},{aot::lookup(component_scope4, output.file,Location{3,28},"\143\157\154\165\155\156\163"),Location{3,28}},{aot::lookup(component_scope4, output.file,Location{3,37},"\155\141\162\147\151\156"),Location{3,37}},{aot::lookup(component_scope4, output.file,Location{3,45},"\143\141\162\144\137\164\157\160"),Location{3,45}},{aot::lookup(component_scope4, output.file,Location{3,55},"\147\141\160"),Location{3,55}},{aot::lookup(component_scope4, output.file,Location{3,60},"\143\141\162\144\137\150\145\151\147\150\164"),Location{3,60}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 488 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":4,"source_column":27,"context":"property.text","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 4 "dashboard_change.gui"
node5.text=std::get<std::string>(aot::binary(output.file,Location{4,27},"\053",aot::binary(output.file,Location{4,19},"\053",aot::lookup(component_scope4, output.file,Location{4,11},"\143\141\160\164\151\157\156"),pc::Value{std::string("\040\075\040")}),aot::string(aot::lookup(component_scope4, output.file,Location{4,36},"\141\155\157\165\156\164"))));
#line 492 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":5,"source_column":12,"context":"property.value","component_calls":[{"name":"MetricCard","line":13,"column":11}]}
#line 5 "dashboard_change.gui"
node5.value=aot::lookup(component_scope4, output.file,Location{5,12},"\141\155\157\165\156\164");
#line 496 "generated_renderers.hpp"
output.finish(component_scope4,std::move(node5));}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\115\145\164\162\151\143\103\141\162\144",Location{13,11}); }}
}}
output.step(Location{15,5});
{
// gui-map {"source_file":"dashboard_change.gui","source_line":15,"source_column":12,"context":"node.id"}
#line 15 "dashboard_change.gui"
auto id6=std::get<std::string>(pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\165\160\144\141\164\145\055\154\141\164\145\156\143\171")});
#line 505 "generated_renderers.hpp"
output.reserve(id6,Location{15,5});
// gui-map {"source_file":"dashboard_change.gui","source_line":15,"source_column":49,"context":"node.layout"}
#line 15 "dashboard_change.gui"
pc::Node node6{id6,"\142\165\164\164\157\156",aot::bounds(output.file,Location{15,49},"\146\151\170\145\144",{{pc::Value{std::int64_t{24}},Location{15,55}},{pc::Value{std::int64_t{500}},Location{15,59}},{pc::Value{std::int64_t{180}},Location{15,64}},{pc::Value{std::int64_t{32}},Location{15,69}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 510 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":15,"source_column":102,"context":"property.on"}
#line 15 "dashboard_change.gui"
output.result.events[id6]="\165\160\144\141\164\145\137\154\141\164\145\156\143\171";
#line 514 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":15,"source_column":80,"context":"property.text"}
#line 15 "dashboard_change.gui"
node6.text=std::get<std::string>(pc::Value{std::string("\125\160\144\141\164\145\040\154\141\164\145\156\143\171")});
#line 518 "generated_renderers.hpp"
output.finish(root_scope,std::move(node6));}
}
output.step(Location{17,3});
// gui-map {"source_file":"dashboard_change.gui","source_line":17,"source_column":15,"context":"condition"}
#line 17 "dashboard_change.gui"
if (std::get<bool>(aot::binary(output.file,Location{17,15},"\075\075",aot::lookup(root_scope, output.file,Location{17,8},"\163\164\141\164\165\163"),pc::Value{std::string("\145\162\162\157\162")}))) {
#line 525 "generated_renderers.hpp"
output.step(Location{18,5});
{
// gui-map {"source_file":"dashboard_change.gui","source_line":18,"source_column":11,"context":"node.id"}
#line 18 "dashboard_change.gui"
auto id8=std::get<std::string>(pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\145\162\162\157\162")});
#line 531 "generated_renderers.hpp"
output.reserve(id8,Location{18,5});
// gui-map {"source_file":"dashboard_change.gui","source_line":18,"source_column":39,"context":"node.layout"}
#line 18 "dashboard_change.gui"
pc::Node node8{id8,"\145\162\162\157\162",aot::bounds(output.file,Location{18,39},"\163\164\162\145\164\143\150",{{aot::lookup(root_scope, output.file,Location{18,47},"\155\141\162\147\151\156"),Location{18,47}},{pc::Value{std::int64_t{100}},Location{18,55}},{pc::Value{std::int64_t{32}},Location{18,60}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 536 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":18,"source_column":71,"context":"property.text"}
#line 18 "dashboard_change.gui"
node8.text=std::get<std::string>(aot::lookup(root_scope, output.file,Location{18,71},"\143\157\156\156\145\143\164\151\157\156\137\145\162\162\157\162"));
#line 540 "generated_renderers.hpp"
output.finish(root_scope,std::move(node8));}
output.step(Location{19,5});
{
// gui-map {"source_file":"dashboard_change.gui","source_line":19,"source_column":12,"context":"node.id"}
#line 19 "dashboard_change.gui"
auto id9=std::get<std::string>(pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\162\145\164\162\171")});
#line 547 "generated_renderers.hpp"
output.reserve(id9,Location{19,5});
// gui-map {"source_file":"dashboard_change.gui","source_line":19,"source_column":40,"context":"node.layout"}
#line 19 "dashboard_change.gui"
pc::Node node9{id9,"\142\165\164\164\157\156",aot::bounds(output.file,Location{19,40},"\146\151\170\145\144",{{aot::lookup(root_scope, output.file,Location{19,46},"\155\141\162\147\151\156"),Location{19,46}},{pc::Value{std::int64_t{156}},Location{19,54}},{pc::Value{std::int64_t{160}},Location{19,59}},{pc::Value{std::int64_t{32}},Location{19,64}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 552 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":19,"source_column":88,"context":"property.on"}
#line 19 "dashboard_change.gui"
output.result.events[id9]="\162\145\164\162\171";
#line 556 "generated_renderers.hpp"
// gui-map {"source_file":"dashboard_change.gui","source_line":19,"source_column":75,"context":"property.text"}
#line 19 "dashboard_change.gui"
node9.text=std::get<std::string>(pc::Value{std::string("\122\145\164\162\171")});
#line 560 "generated_renderers.hpp"
output.finish(root_scope,std::move(node9));}
}
return std::move(output.result);}
inline CompiledView compiled_dashboard_change() {
Schema schema;
schema.values["\142\162\145\141\153\160\157\151\156\164"]=Type::integer;
schema.values["\143\141\162\144\137\150\145\151\147\150\164"]=Type::integer;
schema.values["\143\141\162\144\137\164\157\160"]=Type::integer;
schema.values["\143\157\156\156\145\143\164\151\157\156\137\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153"]=Type::boolean;
schema.values["\144\141\162\153\056\141\143\143\145\156\164"]=Type::string;
schema.values["\144\141\162\153\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\144\141\162\153\056\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\144\141\162\153\056\164\145\170\164"]=Type::string;
schema.values["\147\141\160"]=Type::integer;
schema.values["\150\145\151\147\150\164"]=Type::integer;
schema.values["\154\151\147\150\164\056\141\143\143\145\156\164"]=Type::string;
schema.values["\154\151\147\150\164\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\154\151\147\150\164\056\145\162\162\157\162"]=Type::string;
schema.values["\154\151\147\150\164\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\154\151\147\150\164\056\164\145\170\164"]=Type::string;
schema.values["\155\141\162\147\151\156"]=Type::integer;
schema.values["\156\141\162\162\157\167\137\143\157\154\165\155\156\163"]=Type::integer;
schema.values["\163\164\141\164\165\163"]=Type::string;
schema.values["\167\151\144\145\137\143\157\154\165\155\156\163"]=Type::integer;
schema.values["\167\151\144\164\150"]=Type::integer;
schema.collections["\143\141\162\144\163"]={{"\151\144",Type::string},{"\164\151\164\154\145",Type::string},{"\166\141\154\165\145",Type::integer},};
return CompiledView(1,"\144\141\163\150\142\157\141\162\144\137\143\150\141\156\147\145\056\147\165\151","\144\141\163\150\142\157\141\162\144",std::move(schema),{{"\162\145\164\162\171",Type::null_value},{"\165\160\144\141\164\145\137\154\141\164\145\156\143\171",Type::null_value},},render_dashboard_change);}
inline Interpreter::Result render_dynamic_list(const Environment& env,int sequence,std::string event) {
aot::Output output("\144\171\156\141\155\151\143\137\154\151\163\164\056\147\165\151","\144\141\163\150\142\157\141\162\144",env,sequence,std::move(event));
const EvaluationScope root_scope(env);
output.step(Location{18,3});
{
// gui-map {"source_file":"dynamic_list.gui","source_line":18,"source_column":10,"context":"node.id"}
#line 18 "dynamic_list.gui"
auto id0=std::get<std::string>(pc::Value{std::string("\144\171\156\141\155\151\143\056\162\157\157\164")});
#line 598 "generated_renderers.hpp"
output.reserve(id0,Location{18,3});
// gui-map {"source_file":"dynamic_list.gui","source_line":18,"source_column":35,"context":"node.layout"}
#line 18 "dynamic_list.gui"
pc::Node node0{id0,"\143\141\156\166\141\163",aot::bounds(output.file,Location{18,35},"\146\151\154\154",{},output.result.frame.width,output.result.frame.height),"",{},true};
#line 603 "generated_renderers.hpp"
output.finish(root_scope,std::move(node0));}
output.step(Location{19,3});
{
// gui-map {"source_file":"dynamic_list.gui","source_line":19,"source_column":9,"context":"node.id"}
#line 19 "dynamic_list.gui"
auto id1=std::get<std::string>(pc::Value{std::string("\144\171\156\141\155\151\143\056\164\151\164\154\145")});
#line 610 "generated_renderers.hpp"
output.reserve(id1,Location{19,3});
// gui-map {"source_file":"dynamic_list.gui","source_line":19,"source_column":35,"context":"node.layout"}
#line 19 "dynamic_list.gui"
pc::Node node1{id1,"\154\141\142\145\154",aot::bounds(output.file,Location{19,35},"\146\151\170\145\144",{{pc::Value{std::int64_t{24}},Location{19,41}},{pc::Value{std::int64_t{24}},Location{19,45}},{pc::Value{std::int64_t{1000}},Location{19,49}},{pc::Value{std::int64_t{32}},Location{19,55}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 615 "generated_renderers.hpp"
// gui-map {"source_file":"dynamic_list.gui","source_line":19,"source_column":66,"context":"property.text"}
#line 19 "dynamic_list.gui"
node1.text=std::get<std::string>(pc::Value{std::string("\104\171\156\141\155\151\143\040\143\141\162\144\163")});
#line 619 "generated_renderers.hpp"
output.finish(root_scope,std::move(node1));}
output.step(Location{20,3});
{
// gui-map {"source_file":"dynamic_list.gui","source_line":20,"source_column":3,"context":"repeat.collection"}
#line 20 "dynamic_list.gui"
const auto& records2 = root_scope.records("\143\141\162\144\163");
#line 626 "generated_renderers.hpp"
if (records2.size()>4096) aot::fail(output.file,Location{20,3},"E_LIMIT","repeat exceeds 4096 records");
for (std::size_t index2=0;index2<records2.size();++index2) { output.step(Location{20,3}); auto scope2=root_scope.fork();
scope2.bind("index",static_cast<std::int64_t>(index2));
for (const auto& [key,value]:records2[index2]) scope2.bind("\143\141\162\144\056"+key,value);
output.step(Location{20,26});
{ try { auto component_scope3=root_scope.fork();
// gui-map {"source_file":"dynamic_list.gui","source_line":20,"source_column":34,"context":"component.argument.key","component_calls":[{"name":"Row","line":20,"column":30}]}
#line 20 "dynamic_list.gui"
component_scope3.bind("\153\145\171",aot::lookup(scope2, output.file,Location{20,34},"\143\141\162\144\056\151\144"));
#line 636 "generated_renderers.hpp"
// gui-map {"source_file":"dynamic_list.gui","source_line":20,"source_column":43,"context":"component.argument.caption","component_calls":[{"name":"Row","line":20,"column":30}]}
#line 20 "dynamic_list.gui"
component_scope3.bind("\143\141\160\164\151\157\156",aot::lookup(scope2, output.file,Location{20,43},"\143\141\162\144\056\164\151\164\154\145"));
#line 640 "generated_renderers.hpp"
// gui-map {"source_file":"dynamic_list.gui","source_line":20,"source_column":55,"context":"component.argument.amount","component_calls":[{"name":"Row","line":20,"column":30}]}
#line 20 "dynamic_list.gui"
component_scope3.bind("\141\155\157\165\156\164",aot::lookup(scope2, output.file,Location{20,55},"\143\141\162\144\056\166\141\154\165\145"));
#line 644 "generated_renderers.hpp"
// gui-map {"source_file":"dynamic_list.gui","source_line":20,"source_column":67,"context":"component.argument.position","component_calls":[{"name":"Row","line":20,"column":30}]}
#line 20 "dynamic_list.gui"
component_scope3.bind("\160\157\163\151\164\151\157\156",aot::lookup(scope2, output.file,Location{20,67},"\151\156\144\145\170"));
#line 648 "generated_renderers.hpp"
output.step(Location{9,3});
{ try { auto component_scope4=root_scope.fork();
// gui-map {"source_file":"dynamic_list.gui","source_line":9,"source_column":19,"context":"component.argument.key","component_calls":[{"name":"Row","line":20,"column":30},{"name":"MetricValue","line":9,"column":7}]}
#line 9 "dynamic_list.gui"
component_scope4.bind("\153\145\171",aot::lookup(component_scope3, output.file,Location{9,19},"\153\145\171"));
#line 654 "generated_renderers.hpp"
// gui-map {"source_file":"dynamic_list.gui","source_line":9,"source_column":24,"context":"component.argument.caption","component_calls":[{"name":"Row","line":20,"column":30},{"name":"MetricValue","line":9,"column":7}]}
#line 9 "dynamic_list.gui"
component_scope4.bind("\143\141\160\164\151\157\156",aot::lookup(component_scope3, output.file,Location{9,24},"\143\141\160\164\151\157\156"));
#line 658 "generated_renderers.hpp"
// gui-map {"source_file":"dynamic_list.gui","source_line":9,"source_column":33,"context":"component.argument.amount","component_calls":[{"name":"Row","line":20,"column":30},{"name":"MetricValue","line":9,"column":7}]}
#line 9 "dynamic_list.gui"
component_scope4.bind("\141\155\157\165\156\164",aot::lookup(component_scope3, output.file,Location{9,33},"\141\155\157\165\156\164"));
#line 662 "generated_renderers.hpp"
// gui-map {"source_file":"dynamic_list.gui","source_line":9,"source_column":41,"context":"component.argument.position","component_calls":[{"name":"Row","line":20,"column":30},{"name":"MetricValue","line":9,"column":7}]}
#line 9 "dynamic_list.gui"
component_scope4.bind("\160\157\163\151\164\151\157\156",aot::lookup(component_scope3, output.file,Location{9,41},"\160\157\163\151\164\151\157\156"));
#line 666 "generated_renderers.hpp"
output.step(Location{2,3});
{
// gui-map {"source_file":"dynamic_list.gui","source_line":2,"source_column":26,"context":"node.id","component_calls":[{"name":"Row","line":20,"column":30},{"name":"MetricValue","line":9,"column":7}]}
#line 2 "dynamic_list.gui"
auto id5=std::get<std::string>(aot::binary(output.file,Location{2,26},"\053",pc::Value{std::string("\144\171\156\141\155\151\143\056\143\141\162\144\056")},aot::lookup(component_scope4, output.file,Location{2,28},"\153\145\171")));
#line 672 "generated_renderers.hpp"
output.reserve(id5,Location{2,3});
// gui-map {"source_file":"dynamic_list.gui","source_line":3,"source_column":13,"context":"node.layout","component_calls":[{"name":"Row","line":20,"column":30},{"name":"MetricValue","line":9,"column":7}]}
#line 3 "dynamic_list.gui"
pc::Node node5{id5,"\155\145\164\162\151\143",aot::bounds(output.file,Location{3,13},"\146\151\170\145\144",{{pc::Value{std::int64_t{24}},Location{3,19}},{aot::binary(output.file,Location{3,27},"\053",pc::Value{std::int64_t{100}},aot::binary(output.file,Location{3,38},"\052",aot::lookup(component_scope4, output.file,Location{3,29},"\160\157\163\151\164\151\157\156"),pc::Value{std::int64_t{100}})),Location{3,27}},{pc::Value{std::int64_t{600}},Location{3,45}},{pc::Value{std::int64_t{56}},Location{3,50}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 677 "generated_renderers.hpp"
// gui-map {"source_file":"dynamic_list.gui","source_line":4,"source_column":26,"context":"property.text","component_calls":[{"name":"Row","line":20,"column":30},{"name":"MetricValue","line":9,"column":7}]}
#line 4 "dynamic_list.gui"
node5.text=std::get<std::string>(aot::binary(output.file,Location{4,26},"\053",aot::binary(output.file,Location{4,19},"\053",aot::lookup(component_scope4, output.file,Location{4,11},"\143\141\160\164\151\157\156"),pc::Value{std::string("\072\040")}),aot::string(aot::lookup(component_scope4, output.file,Location{4,35},"\141\155\157\165\156\164"))));
#line 681 "generated_renderers.hpp"
// gui-map {"source_file":"dynamic_list.gui","source_line":5,"source_column":12,"context":"property.value","component_calls":[{"name":"Row","line":20,"column":30},{"name":"MetricValue","line":9,"column":7}]}
#line 5 "dynamic_list.gui"
node5.value=aot::lookup(component_scope4, output.file,Location{5,12},"\141\155\157\165\156\164");
#line 685 "generated_renderers.hpp"
output.finish(component_scope4,std::move(node5));}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\115\145\164\162\151\143\126\141\154\165\145",Location{9,7}); }}
output.step(Location{10,3});
{
// gui-map {"source_file":"dynamic_list.gui","source_line":10,"source_column":31,"context":"node.id","component_calls":[{"name":"Row","line":20,"column":30}]}
#line 10 "dynamic_list.gui"
auto id6=std::get<std::string>(aot::binary(output.file,Location{10,31},"\053",pc::Value{std::string("\144\171\156\141\155\151\143\056\151\156\143\162\145\155\145\156\164\056")},aot::lookup(component_scope3, output.file,Location{10,33},"\153\145\171")));
#line 693 "generated_renderers.hpp"
output.reserve(id6,Location{10,3});
// gui-map {"source_file":"dynamic_list.gui","source_line":11,"source_column":13,"context":"node.layout","component_calls":[{"name":"Row","line":20,"column":30}]}
#line 11 "dynamic_list.gui"
pc::Node node6{id6,"\142\165\164\164\157\156",aot::bounds(output.file,Location{11,13},"\146\151\170\145\144",{{pc::Value{std::int64_t{660}},Location{11,19}},{aot::binary(output.file,Location{11,28},"\053",pc::Value{std::int64_t{100}},aot::binary(output.file,Location{11,39},"\052",aot::lookup(component_scope3, output.file,Location{11,30},"\160\157\163\151\164\151\157\156"),pc::Value{std::int64_t{100}})),Location{11,28}},{pc::Value{std::int64_t{140}},Location{11,46}},{pc::Value{std::int64_t{32}},Location{11,51}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 698 "generated_renderers.hpp"
// gui-map {"source_file":"dynamic_list.gui","source_line":14,"source_column":15,"context":"property.argument","component_calls":[{"name":"Row","line":20,"column":30}]}
#line 14 "dynamic_list.gui"
output.result.arguments[id6]=aot::lookup(component_scope3, output.file,Location{14,15},"\153\145\171");
#line 702 "generated_renderers.hpp"
// gui-map {"source_file":"dynamic_list.gui","source_line":13,"source_column":9,"context":"property.on","component_calls":[{"name":"Row","line":20,"column":30}]}
#line 13 "dynamic_list.gui"
output.result.events[id6]="\151\156\143\162\145\155\145\156\164\137\143\141\162\144";
#line 706 "generated_renderers.hpp"
// gui-map {"source_file":"dynamic_list.gui","source_line":12,"source_column":11,"context":"property.text","component_calls":[{"name":"Row","line":20,"column":30}]}
#line 12 "dynamic_list.gui"
node6.text=std::get<std::string>(pc::Value{std::string("\111\156\143\162\145\155\145\156\164")});
#line 710 "generated_renderers.hpp"
output.finish(component_scope3,std::move(node6));}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\122\157\167",Location{20,30}); }}
}}
return std::move(output.result);}
inline CompiledView compiled_dynamic_list() {
Schema schema;
schema.values["\142\162\145\141\153\160\157\151\156\164"]=Type::integer;
schema.values["\143\141\162\144\137\150\145\151\147\150\164"]=Type::integer;
schema.values["\143\141\162\144\137\164\157\160"]=Type::integer;
schema.values["\143\157\156\156\145\143\164\151\157\156\137\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153"]=Type::boolean;
schema.values["\144\141\162\153\056\141\143\143\145\156\164"]=Type::string;
schema.values["\144\141\162\153\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\144\141\162\153\056\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\144\141\162\153\056\164\145\170\164"]=Type::string;
schema.values["\147\141\160"]=Type::integer;
schema.values["\150\145\151\147\150\164"]=Type::integer;
schema.values["\154\151\147\150\164\056\141\143\143\145\156\164"]=Type::string;
schema.values["\154\151\147\150\164\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\154\151\147\150\164\056\145\162\162\157\162"]=Type::string;
schema.values["\154\151\147\150\164\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\154\151\147\150\164\056\164\145\170\164"]=Type::string;
schema.values["\155\141\162\147\151\156"]=Type::integer;
schema.values["\156\141\162\162\157\167\137\143\157\154\165\155\156\163"]=Type::integer;
schema.values["\163\164\141\164\165\163"]=Type::string;
schema.values["\167\151\144\145\137\143\157\154\165\155\156\163"]=Type::integer;
schema.values["\167\151\144\164\150"]=Type::integer;
schema.collections["\143\141\162\144\163"]={{"\151\144",Type::string},{"\164\151\164\154\145",Type::string},{"\166\141\154\165\145",Type::integer},};
return CompiledView(1,"\144\171\156\141\155\151\143\137\154\151\163\164\056\147\165\151","\144\141\163\150\142\157\141\162\144",std::move(schema),{{"\151\156\143\162\145\155\145\156\164\137\143\141\162\144",Type::string},},render_dynamic_list);}
inline Interpreter::Result render_local_state(const Environment& env,int sequence,std::string event) {
aot::Output output("\154\157\143\141\154\137\163\164\141\164\145\056\147\165\151","\154\157\143\141\154\137\163\164\141\164\145",env,sequence,std::move(event));
const EvaluationScope root_scope(env);
output.step(Location{15,3});
{
// gui-map {"source_file":"local_state.gui","source_line":15,"source_column":10,"context":"node.id"}
#line 15 "local_state.gui"
auto id0=std::get<std::string>(pc::Value{std::string("\154\157\143\141\154\056\162\157\157\164")});
#line 749 "generated_renderers.hpp"
output.reserve(id0,Location{15,3});
// gui-map {"source_file":"local_state.gui","source_line":15,"source_column":33,"context":"node.layout"}
#line 15 "local_state.gui"
pc::Node node0{id0,"\143\141\156\166\141\163",aot::bounds(output.file,Location{15,33},"\146\151\154\154",{},output.result.frame.width,output.result.frame.height),"",{},true};
#line 754 "generated_renderers.hpp"
output.finish(root_scope,std::move(node0));}
output.step(Location{16,3});
{
// gui-map {"source_file":"local_state.gui","source_line":16,"source_column":3,"context":"repeat.collection"}
#line 16 "local_state.gui"
const auto& records1 = root_scope.records("\154\145\146\164\137\162\157\167\163");
#line 761 "generated_renderers.hpp"
if (records1.size()>4096) aot::fail(output.file,Location{16,3},"E_LIMIT","repeat exceeds 4096 records");
for (std::size_t index1=0;index1<records1.size();++index1) { output.step(Location{16,3}); auto scope1=root_scope.fork();
scope1.bind("index",static_cast<std::int64_t>(index1));
for (const auto& [key,value]:records1[index1]) scope1.bind("\162\157\167\056"+key,value);
output.step(Location{16,29});
{ try { auto component_scope2=root_scope.fork();
// gui-map {"source_file":"local_state.gui","source_line":16,"source_column":41,"context":"component.argument.scope","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 16 "local_state.gui"
component_scope2.bind("\163\143\157\160\145",pc::Value{std::string("\154\145\146\164")});
#line 771 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":16,"source_column":49,"context":"component.argument.key","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 16 "local_state.gui"
component_scope2.bind("\153\145\171",aot::lookup(scope1, output.file,Location{16,49},"\162\157\167\056\151\144"));
#line 775 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":16,"source_column":57,"context":"component.argument.caption","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 16 "local_state.gui"
component_scope2.bind("\143\141\160\164\151\157\156",aot::lookup(scope1, output.file,Location{16,57},"\162\157\167\056\164\151\164\154\145"));
#line 779 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":16,"source_column":68,"context":"component.argument.amount","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 16 "local_state.gui"
component_scope2.bind("\141\155\157\165\156\164",aot::lookup(scope1, output.file,Location{16,68},"\162\157\167\056\143\157\165\156\164"));
#line 783 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":16,"source_column":79,"context":"component.argument.position","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 16 "local_state.gui"
component_scope2.bind("\160\157\163\151\164\151\157\156",aot::lookup(scope1, output.file,Location{16,79},"\151\156\144\145\170"));
#line 787 "generated_renderers.hpp"
output.step(Location{2,3});
{
// gui-map {"source_file":"local_state.gui","source_line":2,"source_column":41,"context":"node.id","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 2 "local_state.gui"
auto id3=std::get<std::string>(aot::binary(output.file,Location{2,41},"\053",aot::binary(output.file,Location{2,27},"\053",aot::binary(output.file,Location{2,19},"\053",pc::Value{std::string("\154\157\143\141\154\056")},aot::lookup(component_scope2, output.file,Location{2,21},"\163\143\157\160\145")),pc::Value{std::string("\056\143\157\165\156\164\145\162\056")}),aot::lookup(component_scope2, output.file,Location{2,43},"\153\145\171")));
#line 793 "generated_renderers.hpp"
output.reserve(id3,Location{2,3});
// gui-map {"source_file":"local_state.gui","source_line":3,"source_column":13,"context":"node.layout","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 3 "local_state.gui"
pc::Node node3{id3,"\155\145\164\162\151\143",aot::bounds(output.file,Location{3,13},"\146\151\170\145\144",{{(std::get<bool>(aot::binary(output.file,Location{3,32},"\075\075",aot::lookup(component_scope2, output.file,Location{3,26},"\163\143\157\160\145"),pc::Value{std::string("\154\145\146\164")})) ? pc::Value{std::int64_t{24}} : pc::Value{std::int64_t{744}}),Location{3,19}},{aot::binary(output.file,Location{3,57},"\053",pc::Value{std::int64_t{100}},aot::binary(output.file,Location{3,68},"\052",aot::lookup(component_scope2, output.file,Location{3,59},"\160\157\163\151\164\151\157\156"),pc::Value{std::int64_t{100}})),Location{3,57}},{pc::Value{std::int64_t{400}},Location{3,75}},{pc::Value{std::int64_t{56}},Location{3,80}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 798 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":4,"source_column":26,"context":"property.text","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 4 "local_state.gui"
node3.text=std::get<std::string>(aot::binary(output.file,Location{4,26},"\053",aot::binary(output.file,Location{4,19},"\053",aot::lookup(component_scope2, output.file,Location{4,11},"\143\141\160\164\151\157\156"),pc::Value{std::string("\072\040")}),aot::string(aot::lookup(component_scope2, output.file,Location{4,35},"\141\155\157\165\156\164"))));
#line 802 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":5,"source_column":12,"context":"property.value","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 5 "local_state.gui"
node3.value=aot::lookup(component_scope2, output.file,Location{5,12},"\141\155\157\165\156\164");
#line 806 "generated_renderers.hpp"
output.finish(component_scope2,std::move(node3));}
output.step(Location{7,3});
{
// gui-map {"source_file":"local_state.gui","source_line":7,"source_column":43,"context":"node.id","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 7 "local_state.gui"
auto id4=std::get<std::string>(aot::binary(output.file,Location{7,43},"\053",aot::binary(output.file,Location{7,27},"\053",aot::binary(output.file,Location{7,19},"\053",pc::Value{std::string("\154\157\143\141\154\056")},aot::lookup(component_scope2, output.file,Location{7,21},"\163\143\157\160\145")),pc::Value{std::string("\056\151\156\143\162\145\155\145\156\164\056")}),aot::lookup(component_scope2, output.file,Location{7,45},"\153\145\171")));
#line 813 "generated_renderers.hpp"
output.reserve(id4,Location{7,3});
// gui-map {"source_file":"local_state.gui","source_line":8,"source_column":13,"context":"node.layout","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 8 "local_state.gui"
pc::Node node4{id4,"\142\165\164\164\157\156",aot::bounds(output.file,Location{8,13},"\146\151\170\145\144",{{(std::get<bool>(aot::binary(output.file,Location{8,32},"\075\075",aot::lookup(component_scope2, output.file,Location{8,26},"\163\143\157\160\145"),pc::Value{std::string("\154\145\146\164")})) ? pc::Value{std::int64_t{440}} : pc::Value{std::int64_t{1160}}),Location{8,19}},{aot::binary(output.file,Location{8,59},"\053",pc::Value{std::int64_t{100}},aot::binary(output.file,Location{8,70},"\052",aot::lookup(component_scope2, output.file,Location{8,61},"\160\157\163\151\164\151\157\156"),pc::Value{std::int64_t{100}})),Location{8,59}},{pc::Value{std::int64_t{140}},Location{8,77}},{pc::Value{std::int64_t{32}},Location{8,82}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 818 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":11,"source_column":27,"context":"property.argument","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 11 "local_state.gui"
output.result.arguments[id4]=aot::binary(output.file,Location{11,27},"\053",aot::binary(output.file,Location{11,21},"\053",aot::lookup(component_scope2, output.file,Location{11,15},"\163\143\157\160\145"),pc::Value{std::string("\072")}),aot::lookup(component_scope2, output.file,Location{11,29},"\153\145\171"));
#line 822 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":10,"source_column":9,"context":"property.on","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 10 "local_state.gui"
output.result.events[id4]="\151\156\143\162\145\155\145\156\164\137\154\157\143\141\154";
#line 826 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":9,"source_column":11,"context":"property.text","component_calls":[{"name":"Counter","line":16,"column":33}]}
#line 9 "local_state.gui"
node4.text=std::get<std::string>(pc::Value{std::string("\111\156\143\162\145\155\145\156\164")});
#line 830 "generated_renderers.hpp"
output.finish(component_scope2,std::move(node4));}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\103\157\165\156\164\145\162",Location{16,33}); }}
}}
output.step(Location{17,3});
{
// gui-map {"source_file":"local_state.gui","source_line":17,"source_column":3,"context":"repeat.collection"}
#line 17 "local_state.gui"
const auto& records5 = root_scope.records("\162\151\147\150\164\137\162\157\167\163");
#line 839 "generated_renderers.hpp"
if (records5.size()>4096) aot::fail(output.file,Location{17,3},"E_LIMIT","repeat exceeds 4096 records");
for (std::size_t index5=0;index5<records5.size();++index5) { output.step(Location{17,3}); auto scope5=root_scope.fork();
scope5.bind("index",static_cast<std::int64_t>(index5));
for (const auto& [key,value]:records5[index5]) scope5.bind("\162\157\167\056"+key,value);
output.step(Location{17,30});
{ try { auto component_scope6=root_scope.fork();
// gui-map {"source_file":"local_state.gui","source_line":17,"source_column":42,"context":"component.argument.scope","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 17 "local_state.gui"
component_scope6.bind("\163\143\157\160\145",pc::Value{std::string("\162\151\147\150\164")});
#line 849 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":17,"source_column":51,"context":"component.argument.key","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 17 "local_state.gui"
component_scope6.bind("\153\145\171",aot::lookup(scope5, output.file,Location{17,51},"\162\157\167\056\151\144"));
#line 853 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":17,"source_column":59,"context":"component.argument.caption","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 17 "local_state.gui"
component_scope6.bind("\143\141\160\164\151\157\156",aot::lookup(scope5, output.file,Location{17,59},"\162\157\167\056\164\151\164\154\145"));
#line 857 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":17,"source_column":70,"context":"component.argument.amount","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 17 "local_state.gui"
component_scope6.bind("\141\155\157\165\156\164",aot::lookup(scope5, output.file,Location{17,70},"\162\157\167\056\143\157\165\156\164"));
#line 861 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":17,"source_column":81,"context":"component.argument.position","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 17 "local_state.gui"
component_scope6.bind("\160\157\163\151\164\151\157\156",aot::lookup(scope5, output.file,Location{17,81},"\151\156\144\145\170"));
#line 865 "generated_renderers.hpp"
output.step(Location{2,3});
{
// gui-map {"source_file":"local_state.gui","source_line":2,"source_column":41,"context":"node.id","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 2 "local_state.gui"
auto id7=std::get<std::string>(aot::binary(output.file,Location{2,41},"\053",aot::binary(output.file,Location{2,27},"\053",aot::binary(output.file,Location{2,19},"\053",pc::Value{std::string("\154\157\143\141\154\056")},aot::lookup(component_scope6, output.file,Location{2,21},"\163\143\157\160\145")),pc::Value{std::string("\056\143\157\165\156\164\145\162\056")}),aot::lookup(component_scope6, output.file,Location{2,43},"\153\145\171")));
#line 871 "generated_renderers.hpp"
output.reserve(id7,Location{2,3});
// gui-map {"source_file":"local_state.gui","source_line":3,"source_column":13,"context":"node.layout","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 3 "local_state.gui"
pc::Node node7{id7,"\155\145\164\162\151\143",aot::bounds(output.file,Location{3,13},"\146\151\170\145\144",{{(std::get<bool>(aot::binary(output.file,Location{3,32},"\075\075",aot::lookup(component_scope6, output.file,Location{3,26},"\163\143\157\160\145"),pc::Value{std::string("\154\145\146\164")})) ? pc::Value{std::int64_t{24}} : pc::Value{std::int64_t{744}}),Location{3,19}},{aot::binary(output.file,Location{3,57},"\053",pc::Value{std::int64_t{100}},aot::binary(output.file,Location{3,68},"\052",aot::lookup(component_scope6, output.file,Location{3,59},"\160\157\163\151\164\151\157\156"),pc::Value{std::int64_t{100}})),Location{3,57}},{pc::Value{std::int64_t{400}},Location{3,75}},{pc::Value{std::int64_t{56}},Location{3,80}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 876 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":4,"source_column":26,"context":"property.text","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 4 "local_state.gui"
node7.text=std::get<std::string>(aot::binary(output.file,Location{4,26},"\053",aot::binary(output.file,Location{4,19},"\053",aot::lookup(component_scope6, output.file,Location{4,11},"\143\141\160\164\151\157\156"),pc::Value{std::string("\072\040")}),aot::string(aot::lookup(component_scope6, output.file,Location{4,35},"\141\155\157\165\156\164"))));
#line 880 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":5,"source_column":12,"context":"property.value","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 5 "local_state.gui"
node7.value=aot::lookup(component_scope6, output.file,Location{5,12},"\141\155\157\165\156\164");
#line 884 "generated_renderers.hpp"
output.finish(component_scope6,std::move(node7));}
output.step(Location{7,3});
{
// gui-map {"source_file":"local_state.gui","source_line":7,"source_column":43,"context":"node.id","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 7 "local_state.gui"
auto id8=std::get<std::string>(aot::binary(output.file,Location{7,43},"\053",aot::binary(output.file,Location{7,27},"\053",aot::binary(output.file,Location{7,19},"\053",pc::Value{std::string("\154\157\143\141\154\056")},aot::lookup(component_scope6, output.file,Location{7,21},"\163\143\157\160\145")),pc::Value{std::string("\056\151\156\143\162\145\155\145\156\164\056")}),aot::lookup(component_scope6, output.file,Location{7,45},"\153\145\171")));
#line 891 "generated_renderers.hpp"
output.reserve(id8,Location{7,3});
// gui-map {"source_file":"local_state.gui","source_line":8,"source_column":13,"context":"node.layout","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 8 "local_state.gui"
pc::Node node8{id8,"\142\165\164\164\157\156",aot::bounds(output.file,Location{8,13},"\146\151\170\145\144",{{(std::get<bool>(aot::binary(output.file,Location{8,32},"\075\075",aot::lookup(component_scope6, output.file,Location{8,26},"\163\143\157\160\145"),pc::Value{std::string("\154\145\146\164")})) ? pc::Value{std::int64_t{440}} : pc::Value{std::int64_t{1160}}),Location{8,19}},{aot::binary(output.file,Location{8,59},"\053",pc::Value{std::int64_t{100}},aot::binary(output.file,Location{8,70},"\052",aot::lookup(component_scope6, output.file,Location{8,61},"\160\157\163\151\164\151\157\156"),pc::Value{std::int64_t{100}})),Location{8,59}},{pc::Value{std::int64_t{140}},Location{8,77}},{pc::Value{std::int64_t{32}},Location{8,82}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 896 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":11,"source_column":27,"context":"property.argument","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 11 "local_state.gui"
output.result.arguments[id8]=aot::binary(output.file,Location{11,27},"\053",aot::binary(output.file,Location{11,21},"\053",aot::lookup(component_scope6, output.file,Location{11,15},"\163\143\157\160\145"),pc::Value{std::string("\072")}),aot::lookup(component_scope6, output.file,Location{11,29},"\153\145\171"));
#line 900 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":10,"source_column":9,"context":"property.on","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 10 "local_state.gui"
output.result.events[id8]="\151\156\143\162\145\155\145\156\164\137\154\157\143\141\154";
#line 904 "generated_renderers.hpp"
// gui-map {"source_file":"local_state.gui","source_line":9,"source_column":11,"context":"property.text","component_calls":[{"name":"Counter","line":17,"column":34}]}
#line 9 "local_state.gui"
node8.text=std::get<std::string>(pc::Value{std::string("\111\156\143\162\145\155\145\156\164")});
#line 908 "generated_renderers.hpp"
output.finish(component_scope6,std::move(node8));}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\103\157\165\156\164\145\162",Location{17,34}); }}
}}
return std::move(output.result);}
inline CompiledView compiled_local_state() {
Schema schema;
schema.values["\144\141\162\153"]=Type::boolean;
schema.values["\144\141\162\153\056\141\143\143\145\156\164"]=Type::string;
schema.values["\144\141\162\153\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\144\141\162\153\056\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\144\141\162\153\056\164\145\170\164"]=Type::string;
schema.values["\150\145\151\147\150\164"]=Type::integer;
schema.values["\154\151\147\150\164\056\141\143\143\145\156\164"]=Type::string;
schema.values["\154\151\147\150\164\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\154\151\147\150\164\056\145\162\162\157\162"]=Type::string;
schema.values["\154\151\147\150\164\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\154\151\147\150\164\056\164\145\170\164"]=Type::string;
schema.values["\154\157\143\141\154\137\147\145\156\145\162\141\164\151\157\156"]=Type::integer;
schema.values["\154\157\143\141\154\137\162\145\154\145\141\163\145\144"]=Type::integer;
schema.values["\167\151\144\164\150"]=Type::integer;
schema.collections["\151\164\145\155\163"]={{"\151\144",Type::string},{"\164\151\164\154\145",Type::string},};
schema.collections["\154\145\146\164\137\162\157\167\163"]={{"\143\157\165\156\164",Type::integer},{"\147\145\156\145\162\141\164\151\157\156",Type::integer},{"\151\144",Type::string},{"\164\151\164\154\145",Type::string},};
schema.collections["\162\151\147\150\164\137\162\157\167\163"]={{"\143\157\165\156\164",Type::integer},{"\147\145\156\145\162\141\164\151\157\156",Type::integer},{"\151\144",Type::string},{"\164\151\164\154\145",Type::string},};
return CompiledView(1,"\154\157\143\141\154\137\163\164\141\164\145\056\147\165\151","\154\157\143\141\154\137\163\164\141\164\145",std::move(schema),{{"\151\156\143\162\145\155\145\156\164\137\154\157\143\141\154",Type::string},},render_local_state);}
inline Interpreter::Result render_nested_state(const Environment& env,int sequence,std::string event) {
aot::Output output("\156\145\163\164\145\144\137\163\164\141\164\145\056\147\165\151","\156\145\163\164\145\144\137\163\164\141\164\145",env,sequence,std::move(event));
const EvaluationScope root_scope(env);
output.step(Location{15,3});
{
// gui-map {"source_file":"nested_state.gui","source_line":15,"source_column":10,"context":"node.id"}
#line 15 "nested_state.gui"
auto id0=std::get<std::string>(pc::Value{std::string("\156\145\163\164\145\144\056\162\157\157\164")});
#line 942 "generated_renderers.hpp"
output.reserve(id0,Location{15,3});
// gui-map {"source_file":"nested_state.gui","source_line":15,"source_column":34,"context":"node.layout"}
#line 15 "nested_state.gui"
pc::Node node0{id0,"\143\141\156\166\141\163",aot::bounds(output.file,Location{15,34},"\146\151\154\154",{},output.result.frame.width,output.result.frame.height),"",{},true};
#line 947 "generated_renderers.hpp"
output.finish(root_scope,std::move(node0));}
output.step(Location{16,3});
{
// gui-map {"source_file":"nested_state.gui","source_line":16,"source_column":9,"context":"node.id"}
#line 16 "nested_state.gui"
auto id1=std::get<std::string>(pc::Value{std::string("\156\145\163\164\145\144\056\157\167\156\145\162")});
#line 954 "generated_renderers.hpp"
output.reserve(id1,Location{16,3});
// gui-map {"source_file":"nested_state.gui","source_line":16,"source_column":34,"context":"node.layout"}
#line 16 "nested_state.gui"
pc::Node node1{id1,"\154\141\142\145\154",aot::bounds(output.file,Location{16,34},"\146\151\170\145\144",{{pc::Value{std::int64_t{24}},Location{16,40}},{pc::Value{std::int64_t{20}},Location{16,44}},{pc::Value{std::int64_t{1000}},Location{16,48}},{pc::Value{std::int64_t{32}},Location{16,54}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 959 "generated_renderers.hpp"
// gui-map {"source_file":"nested_state.gui","source_line":16,"source_column":75,"context":"property.text"}
#line 16 "nested_state.gui"
node1.text=std::get<std::string>(aot::binary(output.file,Location{16,75},"\053",pc::Value{std::string("\117\167\156\145\162\072\040")},aot::lookup(root_scope, output.file,Location{16,77},"\157\167\156\145\162\137\163\154\157\164")));
#line 963 "generated_renderers.hpp"
output.finish(root_scope,std::move(node1));}
output.step(Location{17,3});
{
// gui-map {"source_file":"nested_state.gui","source_line":17,"source_column":3,"context":"repeat.collection"}
#line 17 "nested_state.gui"
const auto& records2 = root_scope.records("\143\145\154\154\163");
#line 970 "generated_renderers.hpp"
if (records2.size()>4096) aot::fail(output.file,Location{17,3},"E_LIMIT","repeat exceeds 4096 records");
for (std::size_t index2=0;index2<records2.size();++index2) { output.step(Location{17,3}); auto scope2=root_scope.fork();
scope2.bind("index",static_cast<std::int64_t>(index2));
for (const auto& [key,value]:records2[index2]) scope2.bind("\162\157\167\056"+key,value);
output.step(Location{18,5});
// gui-map {"source_file":"nested_state.gui","source_line":18,"source_column":10,"context":"condition"}
#line 18 "nested_state.gui"
if (std::get<bool>(aot::lookup(scope2, output.file,Location{18,10},"\162\157\167\056\166\151\163\151\142\154\145"))) {
#line 979 "generated_renderers.hpp"
output.step(Location{18,24});
{ try { auto component_scope4=root_scope.fork();
// gui-map {"source_file":"nested_state.gui","source_line":18,"source_column":42,"context":"component.argument.identity","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 18 "nested_state.gui"
component_scope4.bind("\151\144\145\156\164\151\164\171",aot::lookup(scope2, output.file,Location{18,42},"\162\157\167\056\160\141\164\150"));
#line 985 "generated_renderers.hpp"
// gui-map {"source_file":"nested_state.gui","source_line":18,"source_column":52,"context":"component.argument.caption","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 18 "nested_state.gui"
component_scope4.bind("\143\141\160\164\151\157\156",aot::lookup(scope2, output.file,Location{18,52},"\162\157\167\056\164\151\164\154\145"));
#line 989 "generated_renderers.hpp"
// gui-map {"source_file":"nested_state.gui","source_line":18,"source_column":63,"context":"component.argument.amount","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 18 "nested_state.gui"
component_scope4.bind("\141\155\157\165\156\164",aot::lookup(scope2, output.file,Location{18,63},"\162\157\167\056\143\157\165\156\164"));
#line 993 "generated_renderers.hpp"
// gui-map {"source_file":"nested_state.gui","source_line":18,"source_column":74,"context":"component.argument.depth","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 18 "nested_state.gui"
component_scope4.bind("\144\145\160\164\150",aot::lookup(scope2, output.file,Location{18,74},"\162\157\167\056\144\145\160\164\150"));
#line 997 "generated_renderers.hpp"
// gui-map {"source_file":"nested_state.gui","source_line":18,"source_column":85,"context":"component.argument.position","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 18 "nested_state.gui"
component_scope4.bind("\160\157\163\151\164\151\157\156",aot::lookup(scope2, output.file,Location{18,85},"\162\157\167\056\160\157\163\151\164\151\157\156"));
#line 1001 "generated_renderers.hpp"
output.step(Location{2,3});
{
// gui-map {"source_file":"nested_state.gui","source_line":2,"source_column":19,"context":"node.id","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 2 "nested_state.gui"
auto id5=std::get<std::string>(aot::binary(output.file,Location{2,19},"\053",aot::lookup(component_scope4, output.file,Location{2,10},"\151\144\145\156\164\151\164\171"),pc::Value{std::string("\056\143\157\165\156\164\145\162")}));
#line 1007 "generated_renderers.hpp"
output.reserve(id5,Location{2,3});
// gui-map {"source_file":"nested_state.gui","source_line":3,"source_column":13,"context":"node.layout","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 3 "nested_state.gui"
pc::Node node5{id5,"\155\145\164\162\151\143",aot::bounds(output.file,Location{3,13},"\146\151\170\145\144",{{aot::binary(output.file,Location{3,22},"\053",pc::Value{std::int64_t{24}},aot::binary(output.file,Location{3,30},"\052",aot::lookup(component_scope4, output.file,Location{3,24},"\144\145\160\164\150"),pc::Value{std::int64_t{48}})),Location{3,22}},{aot::binary(output.file,Location{3,39},"\053",pc::Value{std::int64_t{80}},aot::binary(output.file,Location{3,50},"\052",aot::lookup(component_scope4, output.file,Location{3,41},"\160\157\163\151\164\151\157\156"),pc::Value{std::int64_t{64}})),Location{3,39}},{pc::Value{std::int64_t{400}},Location{3,56}},{pc::Value{std::int64_t{40}},Location{3,61}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1012 "generated_renderers.hpp"
// gui-map {"source_file":"nested_state.gui","source_line":4,"source_column":26,"context":"property.text","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 4 "nested_state.gui"
node5.text=std::get<std::string>(aot::binary(output.file,Location{4,26},"\053",aot::binary(output.file,Location{4,19},"\053",aot::lookup(component_scope4, output.file,Location{4,11},"\143\141\160\164\151\157\156"),pc::Value{std::string("\072\040")}),aot::string(aot::lookup(component_scope4, output.file,Location{4,35},"\141\155\157\165\156\164"))));
#line 1016 "generated_renderers.hpp"
// gui-map {"source_file":"nested_state.gui","source_line":5,"source_column":12,"context":"property.value","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 5 "nested_state.gui"
node5.value=aot::lookup(component_scope4, output.file,Location{5,12},"\141\155\157\165\156\164");
#line 1020 "generated_renderers.hpp"
output.finish(component_scope4,std::move(node5));}
output.step(Location{7,3});
{
// gui-map {"source_file":"nested_state.gui","source_line":7,"source_column":19,"context":"node.id","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 7 "nested_state.gui"
auto id6=std::get<std::string>(aot::binary(output.file,Location{7,19},"\053",aot::lookup(component_scope4, output.file,Location{7,10},"\151\144\145\156\164\151\164\171"),pc::Value{std::string("\056\151\156\143\162\145\155\145\156\164")}));
#line 1027 "generated_renderers.hpp"
output.reserve(id6,Location{7,3});
// gui-map {"source_file":"nested_state.gui","source_line":8,"source_column":13,"context":"node.layout","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 8 "nested_state.gui"
pc::Node node6{id6,"\142\165\164\164\157\156",aot::bounds(output.file,Location{8,13},"\146\151\170\145\144",{{aot::binary(output.file,Location{8,23},"\053",pc::Value{std::int64_t{440}},aot::binary(output.file,Location{8,31},"\052",aot::lookup(component_scope4, output.file,Location{8,25},"\144\145\160\164\150"),pc::Value{std::int64_t{48}})),Location{8,23}},{aot::binary(output.file,Location{8,40},"\053",pc::Value{std::int64_t{80}},aot::binary(output.file,Location{8,51},"\052",aot::lookup(component_scope4, output.file,Location{8,42},"\160\157\163\151\164\151\157\156"),pc::Value{std::int64_t{64}})),Location{8,40}},{pc::Value{std::int64_t{140}},Location{8,57}},{pc::Value{std::int64_t{32}},Location{8,62}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1032 "generated_renderers.hpp"
// gui-map {"source_file":"nested_state.gui","source_line":11,"source_column":15,"context":"property.argument","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 11 "nested_state.gui"
output.result.arguments[id6]=aot::lookup(component_scope4, output.file,Location{11,15},"\151\144\145\156\164\151\164\171");
#line 1036 "generated_renderers.hpp"
// gui-map {"source_file":"nested_state.gui","source_line":10,"source_column":9,"context":"property.on","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 10 "nested_state.gui"
output.result.events[id6]="\151\156\143\162\145\155\145\156\164\137\156\145\163\164\145\144";
#line 1040 "generated_renderers.hpp"
// gui-map {"source_file":"nested_state.gui","source_line":9,"source_column":11,"context":"property.text","component_calls":[{"name":"NestedCounter","line":18,"column":28}]}
#line 9 "nested_state.gui"
node6.text=std::get<std::string>(pc::Value{std::string("\111\156\143\162\145\155\145\156\164")});
#line 1044 "generated_renderers.hpp"
output.finish(component_scope4,std::move(node6));}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\116\145\163\164\145\144\103\157\165\156\164\145\162",Location{18,28}); }}
}
}}
return std::move(output.result);}
inline CompiledView compiled_nested_state() {
Schema schema;
schema.values["\143\162\145\141\164\145\144"]=Type::integer;
schema.values["\144\141\162\153"]=Type::boolean;
schema.values["\144\141\162\153\056\141\143\143\145\156\164"]=Type::string;
schema.values["\144\141\162\153\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\144\141\162\153\056\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\144\141\162\153\056\164\145\170\164"]=Type::string;
schema.values["\150\145\151\147\150\164"]=Type::integer;
schema.values["\154\151\147\150\164\056\141\143\143\145\156\164"]=Type::string;
schema.values["\154\151\147\150\164\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\154\151\147\150\164\056\145\162\162\157\162"]=Type::string;
schema.values["\154\151\147\150\164\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\154\151\147\150\164\056\164\145\170\164"]=Type::string;
schema.values["\154\157\147\151\143\141\154\137\162\145\166\151\163\151\157\156"]=Type::integer;
schema.values["\157\167\156\145\162\137\163\154\157\164"]=Type::string;
schema.values["\162\145\154\145\141\163\145\144"]=Type::integer;
schema.values["\167\151\144\164\150"]=Type::integer;
schema.collections["\142\154\165\145\160\162\151\156\164"]={{"\144\145\160\164\150",Type::integer},{"\151\156\151\164\151\141\154",Type::integer},{"\153\145\171",Type::string},{"\160\162\145\163\145\156\164",Type::boolean},{"\164\151\164\154\145",Type::string},{"\164\171\160\145",Type::string},{"\166\151\163\151\142\154\145",Type::boolean},};
schema.collections["\143\145\154\154\163"]={{"\143\157\165\156\164",Type::integer},{"\144\145\160\164\150",Type::integer},{"\147\145\156\145\162\141\164\151\157\156",Type::integer},{"\160\141\164\150",Type::string},{"\160\157\163\151\164\151\157\156",Type::integer},{"\164\151\164\154\145",Type::string},{"\166\151\163\151\142\154\145",Type::boolean},};
schema.collections["\152\157\165\162\156\141\154"]={{"\147\145\156\145\162\141\164\151\157\156",Type::integer},{"\151\156\151\164\151\141\154",Type::integer},{"\153\151\156\144",Type::string},{"\160\141\164\150",Type::string},};
return CompiledView(1,"\156\145\163\164\145\144\137\163\164\141\164\145\056\147\165\151","\156\145\163\164\145\144\137\163\164\141\164\145",std::move(schema),{{"\151\156\143\162\145\155\145\156\164\137\156\145\163\164\145\144",Type::string},},render_nested_state);}
inline Interpreter::Result render_aot_contract(const Environment& env,int sequence,std::string event) {
aot::Output output("\141\157\164\137\143\157\156\164\162\141\143\164\056\147\165\151","\163\145\164\164\151\156\147\163",env,sequence,std::move(event));
const EvaluationScope root_scope(env);
output.step(Location{2,3});
{
// gui-map {"source_file":"aot_contract.gui","source_line":2,"source_column":9,"context":"node.id"}
#line 2 "aot_contract.gui"
auto id0=std::get<std::string>(pc::Value{std::string("\143\157\156\164\162\141\143\164")});
#line 1081 "generated_renderers.hpp"
output.reserve(id0,Location{2,3});
// gui-map {"source_file":"aot_contract.gui","source_line":3,"source_column":13,"context":"node.layout"}
#line 3 "aot_contract.gui"
pc::Node node0{id0,"\154\141\142\145\154",aot::bounds(output.file,Location{3,13},"\163\164\162\145\164\143\150",{{(std::get<bool>(aot::binary(output.file,Location{3,35},"\075\075",aot::lookup(root_scope, output.file,Location{3,28},"\166\157\154\165\155\145"),pc::Value{std::int64_t{0}})) ? pc::Value{std::int64_t{9999}} : pc::Value{std::int64_t{24}}),Location{3,21}},{pc::Value{std::int64_t{24}},Location{3,52}},{pc::Value{std::int64_t{32}},Location{3,56}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1086 "generated_renderers.hpp"
// gui-map {"source_file":"aot_contract.gui","source_line":6,"source_column":14,"context":"property.enabled"}
#line 6 "aot_contract.gui"
node0.enabled=std::get<bool>(pc::Value{!std::get<bool>(pc::Value{false})});
#line 1090 "generated_renderers.hpp"
// gui-map {"source_file":"aot_contract.gui","source_line":4,"source_column":34,"context":"property.text"}
#line 4 "aot_contract.gui"
node0.text=std::get<std::string>(aot::binary(output.file,Location{4,34},"\053",pc::Value{std::string("\355\225\234\352\270\200\040\042\161\165\157\164\145\042\040\134\040")},aot::string(aot::lookup(root_scope, output.file,Location{4,43},"\166\157\154\165\155\145"))));
#line 1094 "generated_renderers.hpp"
// gui-map {"source_file":"aot_contract.gui","source_line":5,"source_column":12,"context":"property.value"}
#line 5 "aot_contract.gui"
node0.value=(std::get<bool>(aot::binary(output.file,Location{5,26},"\075\075",aot::lookup(root_scope, output.file,Location{5,19},"\166\157\154\165\155\145"),pc::Value{std::int64_t{1}})) ? aot::binary(output.file,Location{5,52},"\053",pc::Value{std::int64_t{9223372036854775807}},pc::Value{std::int64_t{1}}) : pc::Value{std::int64_t{14}});
#line 1098 "generated_renderers.hpp"
output.finish(root_scope,std::move(node0));}
output.step(Location{8,3});
// gui-map {"source_file":"aot_contract.gui","source_line":8,"source_column":15,"context":"condition"}
#line 8 "aot_contract.gui"
if (std::get<bool>(aot::binary(output.file,Location{8,15},"\075\075",aot::lookup(root_scope, output.file,Location{8,8},"\166\157\154\165\155\145"),pc::Value{std::int64_t{2}}))) {
#line 1104 "generated_renderers.hpp"
output.step(Location{8,22});
{
// gui-map {"source_file":"aot_contract.gui","source_line":8,"source_column":28,"context":"node.id"}
#line 8 "aot_contract.gui"
auto id2=std::get<std::string>(pc::Value{std::string("\143\157\156\164\162\141\143\164")});
#line 1110 "generated_renderers.hpp"
output.reserve(id2,Location{8,22});
// gui-map {"source_file":"aot_contract.gui","source_line":8,"source_column":49,"context":"node.layout"}
#line 8 "aot_contract.gui"
pc::Node node2{id2,"\154\141\142\145\154",aot::bounds(output.file,Location{8,49},"\146\151\154\154",{},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1115 "generated_renderers.hpp"
output.finish(root_scope,std::move(node2));}
}
output.step(Location{9,3});
// gui-map {"source_file":"aot_contract.gui","source_line":9,"source_column":15,"context":"condition"}
#line 9 "aot_contract.gui"
if (std::get<bool>(aot::binary(output.file,Location{9,15},"\075\075",aot::lookup(root_scope, output.file,Location{9,8},"\166\157\154\165\155\145"),pc::Value{std::int64_t{3}}))) {
#line 1122 "generated_renderers.hpp"
output.step(Location{10,5});
{
// gui-map {"source_file":"aot_contract.gui","source_line":10,"source_column":11,"context":"node.id"}
#line 10 "aot_contract.gui"
auto id4=std::get<std::string>(pc::Value{std::string("\154\141\172\171")});
#line 1128 "generated_renderers.hpp"
output.reserve(id4,Location{10,5});
// gui-map {"source_file":"aot_contract.gui","source_line":10,"source_column":28,"context":"node.layout"}
#line 10 "aot_contract.gui"
pc::Node node4{id4,"\154\141\142\145\154",aot::bounds(output.file,Location{10,28},"\146\151\170\145\144",{{pc::Value{std::int64_t{0}},Location{10,34}},{pc::Value{std::int64_t{0}},Location{10,37}},{pc::Value{std::int64_t{100}},Location{10,40}},{pc::Value{std::int64_t{32}},Location{10,45}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1133 "generated_renderers.hpp"
// gui-map {"source_file":"aot_contract.gui","source_line":10,"source_column":57,"context":"property.value"}
#line 10 "aot_contract.gui"
node4.value=(std::get<bool>(pc::Value{true}) ? pc::Value{std::int64_t{1}} : aot::binary(output.file,Location{10,93},"\052",pc::Value{std::int64_t{9223372036854775807}},pc::Value{std::int64_t{2}}));
#line 1137 "generated_renderers.hpp"
output.finish(root_scope,std::move(node4));}
}
return std::move(output.result);}
inline CompiledView compiled_aot_contract() {
Schema schema;
schema.values["\143\157\156\164\162\157\154\137\150\145\151\147\150\164"]=Type::integer;
schema.values["\143\157\156\164\162\157\154\137\171"]=Type::integer;
schema.values["\144\141\162\153"]=Type::boolean;
schema.values["\144\141\162\153\056\141\143\143\145\156\164"]=Type::string;
schema.values["\144\141\162\153\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\144\141\162\153\056\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\144\141\162\153\056\164\145\170\164"]=Type::string;
schema.values["\150\145\151\147\150\164"]=Type::integer;
schema.values["\154\141\156\147\165\141\147\145"]=Type::string;
schema.values["\154\151\147\150\164\056\141\143\143\145\156\164"]=Type::string;
schema.values["\154\151\147\150\164\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\154\151\147\150\164\056\145\162\162\157\162"]=Type::string;
schema.values["\154\151\147\150\164\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\154\151\147\150\164\056\164\145\170\164"]=Type::string;
schema.values["\155\141\162\147\151\156"]=Type::integer;
schema.values["\156\157\164\151\146\151\143\141\164\151\157\156\163"]=Type::boolean;
schema.values["\160\151\164\143\150"]=Type::integer;
schema.values["\163\141\166\145\137\143\157\165\156\164"]=Type::integer;
schema.values["\165\163\145\162\156\141\155\145"]=Type::string;
schema.values["\166\141\154\151\144"]=Type::boolean;
schema.values["\166\157\154\165\155\145"]=Type::integer;
schema.values["\167\151\144\164\150"]=Type::integer;
return CompiledView(1,"\141\157\164\137\143\157\156\164\162\141\143\164\056\147\165\151","\163\145\164\164\151\156\147\163",std::move(schema),{},render_aot_contract);}
inline Interpreter::Result render_aot_component(const Environment& env,int sequence,std::string event) {
aot::Output output("\141\157\164\137\143\157\155\160\157\156\145\156\164\056\147\165\151","\163\145\164\164\151\156\147\163",env,sequence,std::move(event));
const EvaluationScope root_scope(env);
output.step(Location{10,3});
{ try { auto component_scope0=root_scope.fork();
// gui-map {"source_file":"aot_component.gui","source_line":10,"source_column":13,"context":"component.argument.key","component_calls":[{"name":"Outer","line":10,"column":7}]}
#line 10 "aot_component.gui"
component_scope0.bind("\153\145\171",pc::Value{std::string("\151\164\145\155")});
#line 1175 "generated_renderers.hpp"
// gui-map {"source_file":"aot_component.gui","source_line":10,"source_column":21,"context":"component.argument.amount","component_calls":[{"name":"Outer","line":10,"column":7}]}
#line 10 "aot_component.gui"
component_scope0.bind("\141\155\157\165\156\164",aot::lookup(root_scope, output.file,Location{10,21},"\166\157\154\165\155\145"));
#line 1179 "generated_renderers.hpp"
output.step(Location{8,45});
{ try { auto component_scope1=root_scope.fork();
// gui-map {"source_file":"aot_component.gui","source_line":8,"source_column":55,"context":"component.argument.key","component_calls":[{"name":"Outer","line":10,"column":7},{"name":"Inner","line":8,"column":49}]}
#line 8 "aot_component.gui"
component_scope1.bind("\153\145\171",aot::lookup(component_scope0, output.file,Location{8,55},"\153\145\171"));
#line 1185 "generated_renderers.hpp"
// gui-map {"source_file":"aot_component.gui","source_line":8,"source_column":60,"context":"component.argument.amount","component_calls":[{"name":"Outer","line":10,"column":7},{"name":"Inner","line":8,"column":49}]}
#line 8 "aot_component.gui"
component_scope1.bind("\141\155\157\165\156\164",aot::lookup(component_scope0, output.file,Location{8,60},"\141\155\157\165\156\164"));
#line 1189 "generated_renderers.hpp"
output.step(Location{2,3});
{
// gui-map {"source_file":"aot_component.gui","source_line":2,"source_column":9,"context":"node.id","component_calls":[{"name":"Outer","line":10,"column":7},{"name":"Inner","line":8,"column":49}]}
#line 2 "aot_component.gui"
auto id2=std::get<std::string>(aot::lookup(component_scope1, output.file,Location{2,9},"\153\145\171"));
#line 1195 "generated_renderers.hpp"
output.reserve(id2,Location{2,3});
// gui-map {"source_file":"aot_component.gui","source_line":3,"source_column":13,"context":"node.layout","component_calls":[{"name":"Outer","line":10,"column":7},{"name":"Inner","line":8,"column":49}]}
#line 3 "aot_component.gui"
pc::Node node2{id2,"\154\141\142\145\154",aot::bounds(output.file,Location{3,13},"\146\151\170\145\144",{{pc::Value{std::int64_t{0}},Location{3,19}},{pc::Value{std::int64_t{0}},Location{3,22}},{pc::Value{std::int64_t{100}},Location{3,25}},{pc::Value{std::int64_t{32}},Location{3,30}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1200 "generated_renderers.hpp"
// gui-map {"source_file":"aot_component.gui","source_line":4,"source_column":21,"context":"property.text","component_calls":[{"name":"Outer","line":10,"column":7},{"name":"Inner","line":8,"column":49}]}
#line 4 "aot_component.gui"
node2.text=std::get<std::string>(aot::binary(output.file,Location{4,21},"\053",pc::Value{std::string("\116\165\155\142\145\162\040")},aot::string(aot::lookup(component_scope1, output.file,Location{4,30},"\141\155\157\165\156\164"))));
#line 1204 "generated_renderers.hpp"
// gui-map {"source_file":"aot_component.gui","source_line":5,"source_column":12,"context":"property.value","component_calls":[{"name":"Outer","line":10,"column":7},{"name":"Inner","line":8,"column":49}]}
#line 5 "aot_component.gui"
node2.value=(std::get<bool>(aot::binary(output.file,Location{5,26},"\075\075",aot::lookup(component_scope1, output.file,Location{5,19},"\141\155\157\165\156\164"),pc::Value{std::int64_t{1}})) ? aot::binary(output.file,Location{5,52},"\053",pc::Value{std::int64_t{9223372036854775807}},pc::Value{std::int64_t{1}}) : aot::lookup(component_scope1, output.file,Location{5,57},"\141\155\157\165\156\164"));
#line 1208 "generated_renderers.hpp"
output.finish(component_scope1,std::move(node2));}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\111\156\156\145\162",Location{8,49}); }}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\117\165\164\145\162",Location{10,7}); }}
output.step(Location{11,3});
// gui-map {"source_file":"aot_component.gui","source_line":11,"source_column":15,"context":"condition"}
#line 11 "aot_component.gui"
if (std::get<bool>(aot::binary(output.file,Location{11,15},"\075\075",aot::lookup(root_scope, output.file,Location{11,8},"\166\157\154\165\155\145"),pc::Value{std::int64_t{2}}))) {
#line 1216 "generated_renderers.hpp"
output.step(Location{11,22});
{ try { auto component_scope4=root_scope.fork();
// gui-map {"source_file":"aot_component.gui","source_line":11,"source_column":32,"context":"component.argument.key","component_calls":[{"name":"Outer","line":11,"column":26}]}
#line 11 "aot_component.gui"
component_scope4.bind("\153\145\171",pc::Value{std::string("\151\164\145\155")});
#line 1222 "generated_renderers.hpp"
// gui-map {"source_file":"aot_component.gui","source_line":11,"source_column":40,"context":"component.argument.amount","component_calls":[{"name":"Outer","line":11,"column":26}]}
#line 11 "aot_component.gui"
component_scope4.bind("\141\155\157\165\156\164",pc::Value{std::int64_t{3}});
#line 1226 "generated_renderers.hpp"
output.step(Location{8,45});
{ try { auto component_scope5=root_scope.fork();
// gui-map {"source_file":"aot_component.gui","source_line":8,"source_column":55,"context":"component.argument.key","component_calls":[{"name":"Outer","line":11,"column":26},{"name":"Inner","line":8,"column":49}]}
#line 8 "aot_component.gui"
component_scope5.bind("\153\145\171",aot::lookup(component_scope4, output.file,Location{8,55},"\153\145\171"));
#line 1232 "generated_renderers.hpp"
// gui-map {"source_file":"aot_component.gui","source_line":8,"source_column":60,"context":"component.argument.amount","component_calls":[{"name":"Outer","line":11,"column":26},{"name":"Inner","line":8,"column":49}]}
#line 8 "aot_component.gui"
component_scope5.bind("\141\155\157\165\156\164",aot::lookup(component_scope4, output.file,Location{8,60},"\141\155\157\165\156\164"));
#line 1236 "generated_renderers.hpp"
output.step(Location{2,3});
{
// gui-map {"source_file":"aot_component.gui","source_line":2,"source_column":9,"context":"node.id","component_calls":[{"name":"Outer","line":11,"column":26},{"name":"Inner","line":8,"column":49}]}
#line 2 "aot_component.gui"
auto id6=std::get<std::string>(aot::lookup(component_scope5, output.file,Location{2,9},"\153\145\171"));
#line 1242 "generated_renderers.hpp"
output.reserve(id6,Location{2,3});
// gui-map {"source_file":"aot_component.gui","source_line":3,"source_column":13,"context":"node.layout","component_calls":[{"name":"Outer","line":11,"column":26},{"name":"Inner","line":8,"column":49}]}
#line 3 "aot_component.gui"
pc::Node node6{id6,"\154\141\142\145\154",aot::bounds(output.file,Location{3,13},"\146\151\170\145\144",{{pc::Value{std::int64_t{0}},Location{3,19}},{pc::Value{std::int64_t{0}},Location{3,22}},{pc::Value{std::int64_t{100}},Location{3,25}},{pc::Value{std::int64_t{32}},Location{3,30}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1247 "generated_renderers.hpp"
// gui-map {"source_file":"aot_component.gui","source_line":4,"source_column":21,"context":"property.text","component_calls":[{"name":"Outer","line":11,"column":26},{"name":"Inner","line":8,"column":49}]}
#line 4 "aot_component.gui"
node6.text=std::get<std::string>(aot::binary(output.file,Location{4,21},"\053",pc::Value{std::string("\116\165\155\142\145\162\040")},aot::string(aot::lookup(component_scope5, output.file,Location{4,30},"\141\155\157\165\156\164"))));
#line 1251 "generated_renderers.hpp"
// gui-map {"source_file":"aot_component.gui","source_line":5,"source_column":12,"context":"property.value","component_calls":[{"name":"Outer","line":11,"column":26},{"name":"Inner","line":8,"column":49}]}
#line 5 "aot_component.gui"
node6.value=(std::get<bool>(aot::binary(output.file,Location{5,26},"\075\075",aot::lookup(component_scope5, output.file,Location{5,19},"\141\155\157\165\156\164"),pc::Value{std::int64_t{1}})) ? aot::binary(output.file,Location{5,52},"\053",pc::Value{std::int64_t{9223372036854775807}},pc::Value{std::int64_t{1}}) : aot::lookup(component_scope5, output.file,Location{5,57},"\141\155\157\165\156\164"));
#line 1255 "generated_renderers.hpp"
output.finish(component_scope5,std::move(node6));}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\111\156\156\145\162",Location{8,49}); }}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\117\165\164\145\162",Location{11,26}); }}
}
return std::move(output.result);}
inline CompiledView compiled_aot_component() {
Schema schema;
schema.values["\143\157\156\164\162\157\154\137\150\145\151\147\150\164"]=Type::integer;
schema.values["\143\157\156\164\162\157\154\137\171"]=Type::integer;
schema.values["\144\141\162\153"]=Type::boolean;
schema.values["\144\141\162\153\056\141\143\143\145\156\164"]=Type::string;
schema.values["\144\141\162\153\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\144\141\162\153\056\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\144\141\162\153\056\164\145\170\164"]=Type::string;
schema.values["\150\145\151\147\150\164"]=Type::integer;
schema.values["\154\141\156\147\165\141\147\145"]=Type::string;
schema.values["\154\151\147\150\164\056\141\143\143\145\156\164"]=Type::string;
schema.values["\154\151\147\150\164\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\154\151\147\150\164\056\145\162\162\157\162"]=Type::string;
schema.values["\154\151\147\150\164\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\154\151\147\150\164\056\164\145\170\164"]=Type::string;
schema.values["\155\141\162\147\151\156"]=Type::integer;
schema.values["\156\157\164\151\146\151\143\141\164\151\157\156\163"]=Type::boolean;
schema.values["\160\151\164\143\150"]=Type::integer;
schema.values["\163\141\166\145\137\143\157\165\156\164"]=Type::integer;
schema.values["\165\163\145\162\156\141\155\145"]=Type::string;
schema.values["\166\141\154\151\144"]=Type::boolean;
schema.values["\166\157\154\165\155\145"]=Type::integer;
schema.values["\167\151\144\164\150"]=Type::integer;
return CompiledView(1,"\141\157\164\137\143\157\155\160\157\156\145\156\164\056\147\165\151","\163\145\164\164\151\156\147\163",std::move(schema),{},render_aot_component);}
inline Interpreter::Result render_aot_argument(const Environment& env,int sequence,std::string event) {
aot::Output output("\141\157\164\137\141\162\147\165\155\145\156\164\056\147\165\151","\144\141\163\150\142\157\141\162\144",env,sequence,std::move(event));
const EvaluationScope root_scope(env);
output.step(Location{10,3});
{
// gui-map {"source_file":"aot_argument.gui","source_line":10,"source_column":3,"context":"repeat.collection"}
#line 10 "aot_argument.gui"
const auto& records0 = root_scope.records("\143\141\162\144\163");
#line 1295 "generated_renderers.hpp"
if (records0.size()>4096) aot::fail(output.file,Location{10,3},"E_LIMIT","repeat exceeds 4096 records");
for (std::size_t index0=0;index0<records0.size();++index0) { output.step(Location{10,3}); auto scope0=root_scope.fork();
scope0.bind("index",static_cast<std::int64_t>(index0));
for (const auto& [key,value]:records0[index0]) scope0.bind("\143\141\162\144\056"+key,value);
output.step(Location{10,26});
{ try { auto component_scope1=root_scope.fork();
// gui-map {"source_file":"aot_argument.gui","source_line":10,"source_column":40,"context":"component.argument.key","component_calls":[{"name":"Increment","line":10,"column":30}]}
#line 10 "aot_argument.gui"
component_scope1.bind("\153\145\171",aot::lookup(scope0, output.file,Location{10,40},"\143\141\162\144\056\151\144"));
#line 1305 "generated_renderers.hpp"
output.step(Location{2,3});
{
// gui-map {"source_file":"aot_argument.gui","source_line":2,"source_column":10,"context":"node.id","component_calls":[{"name":"Increment","line":10,"column":30}]}
#line 2 "aot_argument.gui"
auto id2=std::get<std::string>(aot::lookup(component_scope1, output.file,Location{2,10},"\153\145\171"));
#line 1311 "generated_renderers.hpp"
output.reserve(id2,Location{2,3});
// gui-map {"source_file":"aot_argument.gui","source_line":3,"source_column":13,"context":"node.layout","component_calls":[{"name":"Increment","line":10,"column":30}]}
#line 3 "aot_argument.gui"
pc::Node node2{id2,"\142\165\164\164\157\156",aot::bounds(output.file,Location{3,13},"\146\151\170\145\144",{{pc::Value{std::int64_t{24}},Location{3,19}},{pc::Value{std::int64_t{100}},Location{3,23}},{pc::Value{std::int64_t{140}},Location{3,28}},{pc::Value{std::int64_t{32}},Location{3,33}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1316 "generated_renderers.hpp"
// gui-map {"source_file":"aot_argument.gui","source_line":6,"source_column":15,"context":"property.argument","component_calls":[{"name":"Increment","line":10,"column":30}]}
#line 6 "aot_argument.gui"
output.result.arguments[id2]=aot::lookup(component_scope1, output.file,Location{6,15},"\153\145\171");
#line 1320 "generated_renderers.hpp"
// gui-map {"source_file":"aot_argument.gui","source_line":5,"source_column":9,"context":"property.on","component_calls":[{"name":"Increment","line":10,"column":30}]}
#line 5 "aot_argument.gui"
output.result.events[id2]="\151\156\143\162\145\155\145\156\164\137\143\141\162\144";
#line 1324 "generated_renderers.hpp"
// gui-map {"source_file":"aot_argument.gui","source_line":4,"source_column":11,"context":"property.text","component_calls":[{"name":"Increment","line":10,"column":30}]}
#line 4 "aot_argument.gui"
node2.text=std::get<std::string>(pc::Value{std::string("\111\156\143\162\145\155\145\156\164")});
#line 1328 "generated_renderers.hpp"
output.finish(component_scope1,std::move(node2));}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\111\156\143\162\145\155\145\156\164",Location{10,30}); }}
}}
return std::move(output.result);}
inline CompiledView compiled_aot_argument() {
Schema schema;
schema.values["\142\162\145\141\153\160\157\151\156\164"]=Type::integer;
schema.values["\143\141\162\144\137\150\145\151\147\150\164"]=Type::integer;
schema.values["\143\141\162\144\137\164\157\160"]=Type::integer;
schema.values["\143\157\156\156\145\143\164\151\157\156\137\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153"]=Type::boolean;
schema.values["\144\141\162\153\056\141\143\143\145\156\164"]=Type::string;
schema.values["\144\141\162\153\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\144\141\162\153\056\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\144\141\162\153\056\164\145\170\164"]=Type::string;
schema.values["\147\141\160"]=Type::integer;
schema.values["\150\145\151\147\150\164"]=Type::integer;
schema.values["\154\151\147\150\164\056\141\143\143\145\156\164"]=Type::string;
schema.values["\154\151\147\150\164\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\154\151\147\150\164\056\145\162\162\157\162"]=Type::string;
schema.values["\154\151\147\150\164\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\154\151\147\150\164\056\164\145\170\164"]=Type::string;
schema.values["\155\141\162\147\151\156"]=Type::integer;
schema.values["\156\141\162\162\157\167\137\143\157\154\165\155\156\163"]=Type::integer;
schema.values["\163\164\141\164\165\163"]=Type::string;
schema.values["\167\151\144\145\137\143\157\154\165\155\156\163"]=Type::integer;
schema.values["\167\151\144\164\150"]=Type::integer;
schema.collections["\143\141\162\144\163"]={{"\151\144",Type::string},{"\164\151\164\154\145",Type::string},{"\166\141\154\165\145",Type::integer},};
return CompiledView(1,"\141\157\164\137\141\162\147\165\155\145\156\164\056\147\165\151","\144\141\163\150\142\157\141\162\144",std::move(schema),{{"\151\156\143\162\145\155\145\156\164\137\143\141\162\144",Type::string},},render_aot_argument);}
inline Interpreter::Result render_scope_boundary(const Environment& env,int sequence,std::string event) {
aot::Output output("\163\143\157\160\145\137\142\157\165\156\144\141\162\171\056\147\165\151","\163\143\157\160\145\137\142\157\165\156\144\141\162\171",env,sequence,std::move(event));
const EvaluationScope root_scope(env);
output.step(Location{20,3});
{
// gui-map {"source_file":"scope_boundary.gui","source_line":20,"source_column":10,"context":"node.id"}
#line 20 "scope_boundary.gui"
auto id0=std::get<std::string>(pc::Value{std::string("\142\157\165\156\144\141\162\171\056\162\157\157\164")});
#line 1367 "generated_renderers.hpp"
output.reserve(id0,Location{20,3});
// gui-map {"source_file":"scope_boundary.gui","source_line":20,"source_column":36,"context":"node.layout"}
#line 20 "scope_boundary.gui"
pc::Node node0{id0,"\143\141\156\166\141\163",aot::bounds(output.file,Location{20,36},"\146\151\154\154",{},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1372 "generated_renderers.hpp"
output.finish(root_scope,std::move(node0));}
output.step(Location{21,3});
{
// gui-map {"source_file":"scope_boundary.gui","source_line":21,"source_column":3,"context":"repeat.collection"}
#line 21 "scope_boundary.gui"
const auto& records1 = root_scope.records("\147\162\157\165\160\163");
#line 1379 "generated_renderers.hpp"
if (records1.size()>4096) aot::fail(output.file,Location{21,3},"E_LIMIT","repeat exceeds 4096 records");
for (std::size_t index1=0;index1<records1.size();++index1) { output.step(Location{21,3}); auto scope1=root_scope.fork();
scope1.bind("index",static_cast<std::int64_t>(index1));
for (const auto& [key,value]:records1[index1]) scope1.bind("\147\162\157\165\160\056"+key,value);
output.step(Location{22,5});
{ try { auto component_scope2=root_scope.fork();
// gui-map {"source_file":"scope_boundary.gui","source_line":22,"source_column":15,"context":"component.argument.key","component_calls":[{"name":"Group","line":22,"column":9}]}
#line 22 "scope_boundary.gui"
component_scope2.bind("\153\145\171",aot::lookup(scope1, output.file,Location{22,15},"\147\162\157\165\160\056\151\144"));
#line 1389 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":22,"source_column":25,"context":"component.argument.caption","component_calls":[{"name":"Group","line":22,"column":9}]}
#line 22 "scope_boundary.gui"
component_scope2.bind("\143\141\160\164\151\157\156",aot::lookup(scope1, output.file,Location{22,25},"\147\162\157\165\160\056\164\151\164\154\145"));
#line 1393 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":22,"source_column":38,"context":"component.argument.base","component_calls":[{"name":"Group","line":22,"column":9}]}
#line 22 "scope_boundary.gui"
component_scope2.bind("\142\141\163\145",aot::lookup(scope1, output.file,Location{22,38},"\147\162\157\165\160\056\166\141\154\165\145"));
#line 1397 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":22,"source_column":51,"context":"component.argument.position","component_calls":[{"name":"Group","line":22,"column":9}]}
#line 22 "scope_boundary.gui"
component_scope2.bind("\160\157\163\151\164\151\157\156",aot::lookup(scope1, output.file,Location{22,51},"\151\156\144\145\170"));
#line 1401 "generated_renderers.hpp"
output.step(Location{15,3});
{
// gui-map {"source_file":"scope_boundary.gui","source_line":15,"source_column":3,"context":"repeat.collection","component_calls":[{"name":"Group","line":22,"column":9}]}
#line 15 "scope_boundary.gui"
const auto& records3 = component_scope2.records("\151\164\145\155\163");
#line 1407 "generated_renderers.hpp"
if (records3.size()>4096) aot::fail(output.file,Location{15,3},"E_LIMIT","repeat exceeds 4096 records");
for (std::size_t index3=0;index3<records3.size();++index3) { output.step(Location{15,3}); auto scope3=component_scope2.fork();
scope3.bind("index",static_cast<std::int64_t>(index3));
for (const auto& [key,value]:records3[index3]) scope3.bind("\151\164\145\155\056"+key,value);
output.step(Location{16,5});
{ try { auto component_scope4=root_scope.fork();
// gui-map {"source_file":"scope_boundary.gui","source_line":16,"source_column":14,"context":"component.argument.group_key","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 16 "scope_boundary.gui"
component_scope4.bind("\147\162\157\165\160\137\153\145\171",aot::lookup(scope3, output.file,Location{16,14},"\153\145\171"));
#line 1417 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":16,"source_column":19,"context":"component.argument.caption","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 16 "scope_boundary.gui"
component_scope4.bind("\143\141\160\164\151\157\156",aot::lookup(scope3, output.file,Location{16,19},"\143\141\160\164\151\157\156"));
#line 1421 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":16,"source_column":28,"context":"component.argument.base","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 16 "scope_boundary.gui"
component_scope4.bind("\142\141\163\145",aot::lookup(scope3, output.file,Location{16,28},"\142\141\163\145"));
#line 1425 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":16,"source_column":34,"context":"component.argument.item_key","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 16 "scope_boundary.gui"
component_scope4.bind("\151\164\145\155\137\153\145\171",aot::lookup(scope3, output.file,Location{16,34},"\151\164\145\155\056\151\144"));
#line 1429 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":16,"source_column":43,"context":"component.argument.label","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 16 "scope_boundary.gui"
component_scope4.bind("\154\141\142\145\154",aot::lookup(scope3, output.file,Location{16,43},"\151\164\145\155\056\164\151\164\154\145"));
#line 1433 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":16,"source_column":55,"context":"component.argument.amount","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 16 "scope_boundary.gui"
component_scope4.bind("\141\155\157\165\156\164",aot::lookup(scope3, output.file,Location{16,55},"\151\164\145\155\056\166\141\154\165\145"));
#line 1437 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":16,"source_column":80,"context":"component.argument.position","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 16 "scope_boundary.gui"
component_scope4.bind("\160\157\163\151\164\151\157\156",aot::binary(output.file,Location{16,80},"\053",aot::binary(output.file,Location{16,76},"\052",aot::lookup(scope3, output.file,Location{16,67},"\160\157\163\151\164\151\157\156"),pc::Value{std::int64_t{2}}),aot::lookup(scope3, output.file,Location{16,82},"\151\156\144\145\170")));
#line 1441 "generated_renderers.hpp"
output.step(Location{2,3});
{
// gui-map {"source_file":"scope_boundary.gui","source_line":2,"source_column":45,"context":"node.id","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 2 "scope_boundary.gui"
auto id5=std::get<std::string>(aot::binary(output.file,Location{2,45},"\053",aot::binary(output.file,Location{2,39},"\053",aot::binary(output.file,Location{2,27},"\053",pc::Value{std::string("\142\157\165\156\144\141\162\171\056\143\141\162\144\056")},aot::lookup(component_scope4, output.file,Location{2,29},"\147\162\157\165\160\137\153\145\171")),pc::Value{std::string("\056")}),aot::lookup(component_scope4, output.file,Location{2,47},"\151\164\145\155\137\153\145\171")));
#line 1447 "generated_renderers.hpp"
output.reserve(id5,Location{2,3});
// gui-map {"source_file":"scope_boundary.gui","source_line":3,"source_column":13,"context":"node.layout","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 3 "scope_boundary.gui"
pc::Node node5{id5,"\155\145\164\162\151\143",aot::bounds(output.file,Location{3,13},"\146\151\170\145\144",{{pc::Value{std::int64_t{24}},Location{3,19}},{aot::binary(output.file,Location{3,27},"\053",pc::Value{std::int64_t{100}},aot::binary(output.file,Location{3,38},"\052",aot::lookup(component_scope4, output.file,Location{3,29},"\160\157\163\151\164\151\157\156"),pc::Value{std::int64_t{40}})),Location{3,27}},{pc::Value{std::int64_t{600}},Location{3,44}},{pc::Value{std::int64_t{32}},Location{3,49}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1452 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":4,"source_column":42,"context":"property.text","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 4 "scope_boundary.gui"
node5.text=std::get<std::string>(aot::binary(output.file,Location{4,42},"\053",aot::binary(output.file,Location{4,35},"\053",aot::binary(output.file,Location{4,27},"\053",aot::binary(output.file,Location{4,19},"\053",aot::lookup(component_scope4, output.file,Location{4,11},"\143\141\160\164\151\157\156"),pc::Value{std::string("\040\057\040")}),aot::lookup(component_scope4, output.file,Location{4,29},"\154\141\142\145\154")),pc::Value{std::string("\072\040")}),aot::string(aot::binary(output.file,Location{4,56},"\053",aot::lookup(component_scope4, output.file,Location{4,51},"\142\141\163\145"),aot::lookup(component_scope4, output.file,Location{4,58},"\141\155\157\165\156\164")))));
#line 1456 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":5,"source_column":12,"context":"property.value","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 5 "scope_boundary.gui"
node5.value=(std::get<bool>(aot::binary(output.file,Location{5,30},"\075\075",aot::lookup(component_scope4, output.file,Location{5,19},"\146\141\165\154\164\137\155\157\144\145"),pc::Value{std::int64_t{1}})) ? aot::binary(output.file,Location{5,56},"\053",pc::Value{std::int64_t{9223372036854775807}},aot::lookup(component_scope4, output.file,Location{5,58},"\141\155\157\165\156\164")) : aot::binary(output.file,Location{5,71},"\053",aot::lookup(component_scope4, output.file,Location{5,66},"\142\141\163\145"),aot::lookup(component_scope4, output.file,Location{5,73},"\141\155\157\165\156\164")));
#line 1460 "generated_renderers.hpp"
output.finish(component_scope4,std::move(node5));}
output.step(Location{7,3});
{
// gui-map {"source_file":"scope_boundary.gui","source_line":7,"source_column":50,"context":"node.id","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 7 "scope_boundary.gui"
auto id6=std::get<std::string>(aot::binary(output.file,Location{7,50},"\053",aot::binary(output.file,Location{7,44},"\053",aot::binary(output.file,Location{7,32},"\053",pc::Value{std::string("\142\157\165\156\144\141\162\171\056\151\156\143\162\145\155\145\156\164\056")},aot::lookup(component_scope4, output.file,Location{7,34},"\147\162\157\165\160\137\153\145\171")),pc::Value{std::string("\056")}),aot::lookup(component_scope4, output.file,Location{7,52},"\151\164\145\155\137\153\145\171")));
#line 1467 "generated_renderers.hpp"
output.reserve(id6,Location{7,3});
// gui-map {"source_file":"scope_boundary.gui","source_line":8,"source_column":13,"context":"node.layout","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 8 "scope_boundary.gui"
pc::Node node6{id6,"\142\165\164\164\157\156",aot::bounds(output.file,Location{8,13},"\146\151\170\145\144",{{pc::Value{std::int64_t{660}},Location{8,19}},{aot::binary(output.file,Location{8,28},"\053",pc::Value{std::int64_t{100}},aot::binary(output.file,Location{8,39},"\052",aot::lookup(component_scope4, output.file,Location{8,30},"\160\157\163\151\164\151\157\156"),pc::Value{std::int64_t{40}})),Location{8,28}},{pc::Value{std::int64_t{140}},Location{8,45}},{pc::Value{std::int64_t{32}},Location{8,50}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1472 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":11,"source_column":15,"context":"property.argument","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 11 "scope_boundary.gui"
output.result.arguments[id6]=aot::lookup(component_scope4, output.file,Location{11,15},"\151\164\145\155\137\153\145\171");
#line 1476 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":10,"source_column":9,"context":"property.on","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 10 "scope_boundary.gui"
output.result.events[id6]="\151\156\143\162\145\155\145\156\164\137\151\164\145\155";
#line 1480 "generated_renderers.hpp"
// gui-map {"source_file":"scope_boundary.gui","source_line":9,"source_column":11,"context":"property.text","component_calls":[{"name":"Group","line":22,"column":9},{"name":"Cell","line":16,"column":9}]}
#line 9 "scope_boundary.gui"
node6.text=std::get<std::string>(pc::Value{std::string("\111\156\143\162\145\155\145\156\164")});
#line 1484 "generated_renderers.hpp"
output.finish(component_scope4,std::move(node6));}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\103\145\154\154",Location{16,9}); }}
}}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\107\162\157\165\160",Location{22,9}); }}
}}
return std::move(output.result);}
inline CompiledView compiled_scope_boundary() {
Schema schema;
schema.values["\142\162\145\141\153\160\157\151\156\164"]=Type::integer;
schema.values["\143\141\162\144\137\150\145\151\147\150\164"]=Type::integer;
schema.values["\143\141\162\144\137\164\157\160"]=Type::integer;
schema.values["\143\157\156\156\145\143\164\151\157\156\137\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153"]=Type::boolean;
schema.values["\144\141\162\153\056\141\143\143\145\156\164"]=Type::string;
schema.values["\144\141\162\153\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\144\141\162\153\056\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\144\141\162\153\056\164\145\170\164"]=Type::string;
schema.values["\146\141\165\154\164\137\155\157\144\145"]=Type::integer;
schema.values["\147\141\160"]=Type::integer;
schema.values["\150\145\151\147\150\164"]=Type::integer;
schema.values["\154\151\147\150\164\056\141\143\143\145\156\164"]=Type::string;
schema.values["\154\151\147\150\164\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\154\151\147\150\164\056\145\162\162\157\162"]=Type::string;
schema.values["\154\151\147\150\164\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\154\151\147\150\164\056\164\145\170\164"]=Type::string;
schema.values["\155\141\162\147\151\156"]=Type::integer;
schema.values["\156\141\162\162\157\167\137\143\157\154\165\155\156\163"]=Type::integer;
schema.values["\163\164\141\164\165\163"]=Type::string;
schema.values["\167\151\144\145\137\143\157\154\165\155\156\163"]=Type::integer;
schema.values["\167\151\144\164\150"]=Type::integer;
schema.collections["\147\162\157\165\160\163"]={{"\151\144",Type::string},{"\164\151\164\154\145",Type::string},{"\166\141\154\165\145",Type::integer},};
schema.collections["\151\164\145\155\163"]={{"\151\144",Type::string},{"\164\151\164\154\145",Type::string},{"\166\141\154\165\145",Type::integer},};
return CompiledView(1,"\163\143\157\160\145\137\142\157\165\156\144\141\162\171\056\147\165\151","\163\143\157\160\145\137\142\157\165\156\144\141\162\171",std::move(schema),{{"\151\156\143\162\145\155\145\156\164\137\151\164\145\155",Type::string},},render_scope_boundary);}
inline Interpreter::Result render_empty_schema(const Environment& env,int sequence,std::string event) {
aot::Output output("\145\155\160\164\171\137\163\143\150\145\155\141\056\147\165\151","\145\155\160\164\171\137\163\143\150\145\155\141",env,sequence,std::move(event));
const EvaluationScope root_scope(env);
output.step(Location{15,3});
{
// gui-map {"source_file":"empty_schema.gui","source_line":15,"source_column":10,"context":"node.id"}
#line 15 "empty_schema.gui"
auto id0=std::get<std::string>(pc::Value{std::string("\145\155\160\164\171\056\162\157\157\164")});
#line 1527 "generated_renderers.hpp"
output.reserve(id0,Location{15,3});
// gui-map {"source_file":"empty_schema.gui","source_line":15,"source_column":33,"context":"node.layout"}
#line 15 "empty_schema.gui"
pc::Node node0{id0,"\143\141\156\166\141\163",aot::bounds(output.file,Location{15,33},"\146\151\154\154",{},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1532 "generated_renderers.hpp"
output.finish(root_scope,std::move(node0));}
output.step(Location{16,3});
{
// gui-map {"source_file":"empty_schema.gui","source_line":16,"source_column":3,"context":"repeat.collection"}
#line 16 "empty_schema.gui"
const auto& records1 = root_scope.records("\145\156\164\162\151\145\163");
#line 1539 "generated_renderers.hpp"
if (records1.size()>4096) aot::fail(output.file,Location{16,3},"E_LIMIT","repeat exceeds 4096 records");
for (std::size_t index1=0;index1<records1.size();++index1) { output.step(Location{16,3}); auto scope1=root_scope.fork();
scope1.bind("index",static_cast<std::int64_t>(index1));
for (const auto& [key,value]:records1[index1]) scope1.bind("\145\156\164\162\171\056"+key,value);
output.step(Location{16,29});
{ try { auto component_scope2=root_scope.fork();
// gui-map {"source_file":"empty_schema.gui","source_line":16,"source_column":37,"context":"component.argument.key","component_calls":[{"name":"Row","line":16,"column":33}]}
#line 16 "empty_schema.gui"
component_scope2.bind("\153\145\171",aot::lookup(scope1, output.file,Location{16,37},"\145\156\164\162\171\056\151\144"));
#line 1549 "generated_renderers.hpp"
// gui-map {"source_file":"empty_schema.gui","source_line":16,"source_column":47,"context":"component.argument.caption","component_calls":[{"name":"Row","line":16,"column":33}]}
#line 16 "empty_schema.gui"
component_scope2.bind("\143\141\160\164\151\157\156",aot::lookup(scope1, output.file,Location{16,47},"\145\156\164\162\171\056\164\151\164\154\145"));
#line 1553 "generated_renderers.hpp"
// gui-map {"source_file":"empty_schema.gui","source_line":16,"source_column":60,"context":"component.argument.amount","component_calls":[{"name":"Row","line":16,"column":33}]}
#line 16 "empty_schema.gui"
component_scope2.bind("\141\155\157\165\156\164",aot::lookup(scope1, output.file,Location{16,60},"\145\156\164\162\171\056\166\141\154\165\145"));
#line 1557 "generated_renderers.hpp"
// gui-map {"source_file":"empty_schema.gui","source_line":16,"source_column":73,"context":"component.argument.position","component_calls":[{"name":"Row","line":16,"column":33}]}
#line 16 "empty_schema.gui"
component_scope2.bind("\160\157\163\151\164\151\157\156",aot::lookup(scope1, output.file,Location{16,73},"\151\156\144\145\170"));
#line 1561 "generated_renderers.hpp"
output.step(Location{2,3});
{
// gui-map {"source_file":"empty_schema.gui","source_line":2,"source_column":24,"context":"node.id","component_calls":[{"name":"Row","line":16,"column":33}]}
#line 2 "empty_schema.gui"
auto id3=std::get<std::string>(aot::binary(output.file,Location{2,24},"\053",pc::Value{std::string("\145\155\160\164\171\056\143\141\162\144\056")},aot::lookup(component_scope2, output.file,Location{2,26},"\153\145\171")));
#line 1567 "generated_renderers.hpp"
output.reserve(id3,Location{2,3});
// gui-map {"source_file":"empty_schema.gui","source_line":3,"source_column":13,"context":"node.layout","component_calls":[{"name":"Row","line":16,"column":33}]}
#line 3 "empty_schema.gui"
pc::Node node3{id3,"\155\145\164\162\151\143",aot::bounds(output.file,Location{3,13},"\146\151\170\145\144",{{pc::Value{std::int64_t{24}},Location{3,19}},{aot::binary(output.file,Location{3,27},"\053",pc::Value{std::int64_t{100}},aot::binary(output.file,Location{3,38},"\052",aot::lookup(component_scope2, output.file,Location{3,29},"\160\157\163\151\164\151\157\156"),pc::Value{std::int64_t{100}})),Location{3,27}},{pc::Value{std::int64_t{600}},Location{3,45}},{pc::Value{std::int64_t{56}},Location{3,50}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1572 "generated_renderers.hpp"
// gui-map {"source_file":"empty_schema.gui","source_line":4,"source_column":26,"context":"property.text","component_calls":[{"name":"Row","line":16,"column":33}]}
#line 4 "empty_schema.gui"
node3.text=std::get<std::string>(aot::binary(output.file,Location{4,26},"\053",aot::binary(output.file,Location{4,19},"\053",aot::lookup(component_scope2, output.file,Location{4,11},"\143\141\160\164\151\157\156"),pc::Value{std::string("\072\040")}),aot::string(aot::lookup(component_scope2, output.file,Location{4,35},"\141\155\157\165\156\164"))));
#line 1576 "generated_renderers.hpp"
// gui-map {"source_file":"empty_schema.gui","source_line":5,"source_column":12,"context":"property.value","component_calls":[{"name":"Row","line":16,"column":33}]}
#line 5 "empty_schema.gui"
node3.value=aot::lookup(component_scope2, output.file,Location{5,12},"\141\155\157\165\156\164");
#line 1580 "generated_renderers.hpp"
output.finish(component_scope2,std::move(node3));}
output.step(Location{7,3});
{
// gui-map {"source_file":"empty_schema.gui","source_line":7,"source_column":29,"context":"node.id","component_calls":[{"name":"Row","line":16,"column":33}]}
#line 7 "empty_schema.gui"
auto id4=std::get<std::string>(aot::binary(output.file,Location{7,29},"\053",pc::Value{std::string("\145\155\160\164\171\056\151\156\143\162\145\155\145\156\164\056")},aot::lookup(component_scope2, output.file,Location{7,31},"\153\145\171")));
#line 1587 "generated_renderers.hpp"
output.reserve(id4,Location{7,3});
// gui-map {"source_file":"empty_schema.gui","source_line":8,"source_column":13,"context":"node.layout","component_calls":[{"name":"Row","line":16,"column":33}]}
#line 8 "empty_schema.gui"
pc::Node node4{id4,"\142\165\164\164\157\156",aot::bounds(output.file,Location{8,13},"\146\151\170\145\144",{{pc::Value{std::int64_t{660}},Location{8,19}},{aot::binary(output.file,Location{8,28},"\053",pc::Value{std::int64_t{100}},aot::binary(output.file,Location{8,39},"\052",aot::lookup(component_scope2, output.file,Location{8,30},"\160\157\163\151\164\151\157\156"),pc::Value{std::int64_t{100}})),Location{8,28}},{pc::Value{std::int64_t{140}},Location{8,46}},{pc::Value{std::int64_t{32}},Location{8,51}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1592 "generated_renderers.hpp"
// gui-map {"source_file":"empty_schema.gui","source_line":11,"source_column":15,"context":"property.argument","component_calls":[{"name":"Row","line":16,"column":33}]}
#line 11 "empty_schema.gui"
output.result.arguments[id4]=aot::lookup(component_scope2, output.file,Location{11,15},"\153\145\171");
#line 1596 "generated_renderers.hpp"
// gui-map {"source_file":"empty_schema.gui","source_line":10,"source_column":9,"context":"property.on","component_calls":[{"name":"Row","line":16,"column":33}]}
#line 10 "empty_schema.gui"
output.result.events[id4]="\151\156\143\162\145\155\145\156\164\137\145\156\164\162\171";
#line 1600 "generated_renderers.hpp"
// gui-map {"source_file":"empty_schema.gui","source_line":9,"source_column":11,"context":"property.text","component_calls":[{"name":"Row","line":16,"column":33}]}
#line 9 "empty_schema.gui"
node4.text=std::get<std::string>(pc::Value{std::string("\111\156\143\162\145\155\145\156\164")});
#line 1604 "generated_renderers.hpp"
output.finish(component_scope2,std::move(node4));}
} catch (const Diagnostic& error) { throw component_error(output.file,error,"\122\157\167",Location{16,33}); }}
}}
output.step(Location{17,3});
{
// gui-map {"source_file":"empty_schema.gui","source_line":17,"source_column":3,"context":"repeat.collection"}
#line 17 "empty_schema.gui"
const auto& records5 = root_scope.records("\164\141\147\163");
#line 1613 "generated_renderers.hpp"
if (records5.size()>4096) aot::fail(output.file,Location{17,3},"E_LIMIT","repeat exceeds 4096 records");
for (std::size_t index5=0;index5<records5.size();++index5) { output.step(Location{17,3}); auto scope5=root_scope.fork();
scope5.bind("index",static_cast<std::int64_t>(index5));
for (const auto& [key,value]:records5[index5]) scope5.bind("\164\141\147\056"+key,value);
output.step(Location{18,5});
{
// gui-map {"source_file":"empty_schema.gui","source_line":18,"source_column":24,"context":"node.id"}
#line 18 "empty_schema.gui"
auto id6=std::get<std::string>(aot::binary(output.file,Location{18,24},"\053",pc::Value{std::string("\145\155\160\164\171\056\164\141\147\056")},aot::lookup(scope5, output.file,Location{18,26},"\164\141\147\056\151\144")));
#line 1623 "generated_renderers.hpp"
output.reserve(id6,Location{18,5});
// gui-map {"source_file":"empty_schema.gui","source_line":18,"source_column":43,"context":"node.layout"}
#line 18 "empty_schema.gui"
pc::Node node6{id6,"\154\141\142\145\154",aot::bounds(output.file,Location{18,43},"\146\151\170\145\144",{{pc::Value{std::int64_t{24}},Location{18,49}},{aot::binary(output.file,Location{18,57},"\053",pc::Value{std::int64_t{420}},aot::binary(output.file,Location{18,65},"\052",aot::lookup(scope5, output.file,Location{18,59},"\151\156\144\145\170"),pc::Value{std::int64_t{40}})),Location{18,57}},{pc::Value{std::int64_t{800}},Location{18,71}},{pc::Value{std::int64_t{32}},Location{18,76}},},output.result.frame.width,output.result.frame.height),"",{},true};
#line 1628 "generated_renderers.hpp"
// gui-map {"source_file":"empty_schema.gui","source_line":18,"source_column":87,"context":"property.text"}
#line 18 "empty_schema.gui"
node6.text=std::get<std::string>(aot::lookup(scope5, output.file,Location{18,87},"\164\141\147\056\164\151\164\154\145"));
#line 1632 "generated_renderers.hpp"
output.finish(scope5,std::move(node6));}
}}
return std::move(output.result);}
inline CompiledView compiled_empty_schema() {
Schema schema;
schema.values["\144\141\162\153"]=Type::boolean;
schema.values["\144\141\162\153\056\141\143\143\145\156\164"]=Type::string;
schema.values["\144\141\162\153\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\144\141\162\153\056\145\162\162\157\162"]=Type::string;
schema.values["\144\141\162\153\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\144\141\162\153\056\164\145\170\164"]=Type::string;
schema.values["\150\145\151\147\150\164"]=Type::integer;
schema.values["\154\151\147\150\164\056\141\143\143\145\156\164"]=Type::string;
schema.values["\154\151\147\150\164\056\142\141\143\153\147\162\157\165\156\144"]=Type::string;
schema.values["\154\151\147\150\164\056\145\162\162\157\162"]=Type::string;
schema.values["\154\151\147\150\164\056\163\165\162\146\141\143\145"]=Type::string;
schema.values["\154\151\147\150\164\056\164\145\170\164"]=Type::string;
schema.values["\167\151\144\164\150"]=Type::integer;
schema.collections["\145\156\164\162\151\145\163"]={{"\151\144",Type::string},{"\164\151\164\154\145",Type::string},{"\166\141\154\165\145",Type::integer},};
schema.collections["\164\141\147\163"]={{"\151\144",Type::string},{"\164\151\164\154\145",Type::string},};
return CompiledView(1,"\145\155\160\164\171\137\163\143\150\145\155\141\056\147\165\151","\145\155\160\164\171\137\163\143\150\145\155\141",std::move(schema),{{"\151\156\143\162\145\155\145\156\164\137\145\156\164\162\171",Type::string},},render_empty_schema);}
}
