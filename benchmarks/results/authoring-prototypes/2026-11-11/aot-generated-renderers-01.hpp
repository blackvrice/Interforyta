// Generated native DSL functions; no AST or expected fixture frames.
#pragma once
#include "aot_runtime.hpp"
namespace graphics_ui::declarative_dsl::generated {
inline Interpreter::Result render_settings(const Environment& env,int sequence,std::string event) {
aot::Output output("\163\145\164\164\151\156\147\163\056\147\165\151","\163\145\164\164\151\156\147\163",env,sequence,std::move(event));
{ auto id0=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\162\157\157\164")});
output.reserve(id0,Location{2,3});
pc::Node node0{id0,"\143\141\156\166\141\163",aot::bounds(output.file,Location{2,36},"\146\151\154\154",{},output.result.frame.width,output.result.frame.height),"",{},true};
output.finish(env,std::move(node0));}
{ auto id1=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\164\151\164\154\145")});
output.reserve(id1,Location{3,3});
pc::Node node1{id1,"\154\141\142\145\154",aot::bounds(output.file,Location{3,36},"\163\164\162\145\164\143\150",{{aot::lookup(env, output.file,Location{3,44},"\155\141\162\147\151\156"),Location{3,44}},{pc::Value{std::int64_t{24}},Location{3,52}},{pc::Value{std::int64_t{32}},Location{3,56}},},output.result.frame.width,output.result.frame.height),"",{},true};
node1.text=std::get<std::string>(pc::Value{std::string("\123\145\164\164\151\156\147\163")});
output.finish(env,std::move(node1));}
{ auto id2=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\166\157\154\165\155\145")});
output.reserve(id2,Location{4,3});
pc::Node node2{id2,"\163\154\151\144\145\162",aot::bounds(output.file,Location{5,13},"\163\164\162\145\164\143\150",{{aot::lookup(env, output.file,Location{5,21},"\155\141\162\147\151\156"),Location{5,21}},{aot::lookup(env, output.file,Location{5,29},"\143\157\156\164\162\157\154\137\171"),Location{5,29}},{aot::lookup(env, output.file,Location{5,40},"\143\157\156\164\162\157\154\137\150\145\151\147\150\164"),Location{5,40}},},output.result.frame.width,output.result.frame.height),"",{},true};
output.result.events[id2]="\163\145\164\137\166\157\154\165\155\145";
node2.text=std::get<std::string>(aot::binary(output.file,Location{6,22},"\053",pc::Value{std::string("\126\157\154\165\155\145\072\040")},aot::string(aot::lookup(env, output.file,Location{6,31},"\166\157\154\165\155\145"))));
node2.value=aot::lookup(env, output.file,Location{6,47},"\166\157\154\165\155\145");
output.finish(env,std::move(node2));}
{ auto id3=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\156\157\164\151\146\151\143\141\164\151\157\156\163")});
output.reserve(id3,Location{8,3});
pc::Node node3{id3,"\164\157\147\147\154\145",aot::bounds(output.file,Location{9,13},"\163\164\162\145\164\143\150",{{aot::lookup(env, output.file,Location{9,21},"\155\141\162\147\151\156"),Location{9,21}},{aot::binary(output.file,Location{9,39},"\053",aot::lookup(env, output.file,Location{9,29},"\143\157\156\164\162\157\154\137\171"),aot::lookup(env, output.file,Location{9,41},"\160\151\164\143\150")),Location{9,39}},{aot::lookup(env, output.file,Location{9,48},"\143\157\156\164\162\157\154\137\150\145\151\147\150\164"),Location{9,48}},},output.result.frame.width,output.result.frame.height),"",{},true};
output.result.events[id3]="\163\145\164\137\156\157\164\151\146\151\143\141\164\151\157\156\163";
node3.text=std::get<std::string>(aot::binary(output.file,Location{10,29},"\053",pc::Value{std::string("\116\157\164\151\146\151\143\141\164\151\157\156\163\072\040")},aot::string(aot::lookup(env, output.file,Location{10,38},"\156\157\164\151\146\151\143\141\164\151\157\156\163"))));
node3.value=aot::lookup(env, output.file,Location{10,61},"\156\157\164\151\146\151\143\141\164\151\157\156\163");
output.finish(env,std::move(node3));}
{ auto id4=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\154\141\156\147\165\141\147\145")});
output.reserve(id4,Location{12,3});
pc::Node node4{id4,"\143\157\155\142\157",aot::bounds(output.file,Location{13,13},"\163\164\162\145\164\143\150",{{aot::lookup(env, output.file,Location{13,21},"\155\141\162\147\151\156"),Location{13,21}},{aot::binary(output.file,Location{13,39},"\053",aot::lookup(env, output.file,Location{13,29},"\143\157\156\164\162\157\154\137\171"),aot::binary(output.file,Location{13,47},"\052",aot::lookup(env, output.file,Location{13,41},"\160\151\164\143\150"),pc::Value{std::int64_t{2}})),Location{13,39}},{aot::lookup(env, output.file,Location{13,52},"\143\157\156\164\162\157\154\137\150\145\151\147\150\164"),Location{13,52}},},output.result.frame.width,output.result.frame.height),"",{},true};
output.result.events[id4]="\163\145\164\137\154\141\156\147\165\141\147\145";
node4.text=std::get<std::string>(aot::binary(output.file,Location{14,24},"\053",pc::Value{std::string("\114\141\156\147\165\141\147\145\072\040")},aot::lookup(env, output.file,Location{14,26},"\154\141\156\147\165\141\147\145")));
node4.value=aot::lookup(env, output.file,Location{14,43},"\154\141\156\147\165\141\147\145");
output.finish(env,std::move(node4));}
{ auto id5=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\165\163\145\162\156\141\155\145")});
output.reserve(id5,Location{16,3});
pc::Node node5{id5,"\151\156\160\165\164",aot::bounds(output.file,Location{17,13},"\163\164\162\145\164\143\150",{{aot::lookup(env, output.file,Location{17,21},"\155\141\162\147\151\156"),Location{17,21}},{aot::binary(output.file,Location{17,39},"\053",aot::lookup(env, output.file,Location{17,29},"\143\157\156\164\162\157\154\137\171"),aot::binary(output.file,Location{17,47},"\052",aot::lookup(env, output.file,Location{17,41},"\160\151\164\143\150"),pc::Value{std::int64_t{3}})),Location{17,39}},{aot::lookup(env, output.file,Location{17,52},"\143\157\156\164\162\157\154\137\150\145\151\147\150\164"),Location{17,52}},},output.result.frame.width,output.result.frame.height),"",{},true};
output.result.events[id5]="\163\145\164\137\165\163\145\162\156\141\155\145";
node5.text=std::get<std::string>(aot::binary(output.file,Location{18,24},"\053",pc::Value{std::string("\125\163\145\162\156\141\155\145\072\040")},aot::lookup(env, output.file,Location{18,26},"\165\163\145\162\156\141\155\145")));
node5.value=aot::lookup(env, output.file,Location{18,43},"\165\163\145\162\156\141\155\145");
output.finish(env,std::move(node5));}
{ auto id6=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\144\141\162\153")});
output.reserve(id6,Location{20,3});
pc::Node node6{id6,"\164\157\147\147\154\145",aot::bounds(output.file,Location{21,13},"\163\164\162\145\164\143\150",{{aot::lookup(env, output.file,Location{21,21},"\155\141\162\147\151\156"),Location{21,21}},{aot::binary(output.file,Location{21,39},"\053",aot::lookup(env, output.file,Location{21,29},"\143\157\156\164\162\157\154\137\171"),aot::binary(output.file,Location{21,47},"\052",aot::lookup(env, output.file,Location{21,41},"\160\151\164\143\150"),pc::Value{std::int64_t{4}})),Location{21,39}},{aot::lookup(env, output.file,Location{21,52},"\143\157\156\164\162\157\154\137\150\145\151\147\150\164"),Location{21,52}},},output.result.frame.width,output.result.frame.height),"",{},true};
output.result.events[id6]="\163\145\164\137\144\141\162\153";
node6.text=std::get<std::string>(aot::binary(output.file,Location{22,26},"\053",pc::Value{std::string("\104\141\162\153\040\164\150\145\155\145\072\040")},aot::string(aot::lookup(env, output.file,Location{22,35},"\144\141\162\153"))));
node6.value=aot::lookup(env, output.file,Location{22,49},"\144\141\162\153");
output.finish(env,std::move(node6));}
{ auto id7=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\163\141\166\145")});
output.reserve(id7,Location{24,3});
pc::Node node7{id7,"\142\165\164\164\157\156",aot::bounds(output.file,Location{25,13},"\146\151\170\145\144",{{aot::lookup(env, output.file,Location{25,19},"\155\141\162\147\151\156"),Location{25,19}},{pc::Value{std::int64_t{360}},Location{25,27}},{pc::Value{std::int64_t{160}},Location{25,32}},{pc::Value{std::int64_t{32}},Location{25,37}},},output.result.frame.width,output.result.frame.height),"",{},true};
node7.enabled=std::get<bool>(aot::lookup(env, output.file,Location{26,33},"\166\141\154\151\144"));
output.result.events[id7]="\163\141\166\145";
node7.text=std::get<std::string>(pc::Value{std::string("\123\141\166\145")});
node7.value=aot::lookup(env, output.file,Location{26,12},"\163\141\166\145\137\143\157\165\156\164");
output.finish(env,std::move(node7));}
if (std::get<bool>(pc::Value{!std::get<bool>(aot::lookup(env, output.file,Location{28,9},"\166\141\154\151\144"))})) {
{ auto id9=std::get<std::string>(pc::Value{std::string("\163\145\164\164\151\156\147\163\056\166\141\154\151\144\141\164\151\157\156")});
output.reserve(id9,Location{29,5});
pc::Node node9{id9,"\145\162\162\157\162",aot::bounds(output.file,Location{30,15},"\163\164\162\145\164\143\150",{{aot::lookup(env, output.file,Location{30,23},"\155\141\162\147\151\156"),Location{30,23}},{pc::Value{std::int64_t{416}},Location{30,31}},{pc::Value{std::int64_t{32}},Location{30,36}},},output.result.frame.width,output.result.frame.height),"",{},true};
node9.text=std::get<std::string>(pc::Value{std::string("\125\163\145\162\156\141\155\145\040\155\165\163\164\040\143\157\156\164\141\151\156\040\061\040\164\157\040\063\062\040\143\150\141\162\141\143\164\145\162\163")});
output.finish(env,std::move(node9));}
}
return std::move(output.result);}
inline Interpreter::Result render_dashboard(const Environment& env,int sequence,std::string event) {
aot::Output output("\144\141\163\150\142\157\141\162\144\056\147\165\151","\144\141\163\150\142\157\141\162\144",env,sequence,std::move(event));
{ auto id0=std::get<std::string>(pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\162\157\157\164")});
output.reserve(id0,Location{2,3});
pc::Node node0{id0,"\143\141\156\166\141\163",aot::bounds(output.file,Location{2,37},"\146\151\154\154",{},output.result.frame.width,output.result.frame.height),"",{},true};
node0.value=aot::lookup(env, output.file,Location{2,52},"\144\141\162\153");
output.finish(env,std::move(node0));}
{ auto id1=std::get<std::string>(pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\163\164\141\164\165\163")});
output.reserve(id1,Location{3,3});
pc::Node node1{id1,"\154\141\142\145\154",aot::bounds(output.file,Location{3,38},"\163\164\162\145\164\143\150",{{aot::lookup(env, output.file,Location{3,46},"\155\141\162\147\151\156"),Location{3,46}},{pc::Value{std::int64_t{24}},Location{3,54}},{pc::Value{std::int64_t{32}},Location{3,58}},},output.result.frame.width,output.result.frame.height),"",{},true};
node1.text=std::get<std::string>(aot::title(aot::lookup(env, output.file,Location{3,75},"\163\164\141\164\165\163")));
node1.value=aot::lookup(env, output.file,Location{3,91},"\163\164\141\164\165\163");
output.finish(env,std::move(node1));}
if (std::get<bool>(aot::binary(output.file,Location{4,15},"\075\075",aot::lookup(env, output.file,Location{4,8},"\163\164\141\164\165\163"),pc::Value{std::string("\162\145\141\144\171")}))) {
{ const auto& records3 = env.collections.at("\143\141\162\144\163");
if (records3.size()>4096) aot::fail(output.file,Location{5,5},"E_LIMIT","repeat exceeds 4096 records");
for (std::size_t index3=0;index3<records3.size();++index3) { auto scope3=env;
scope3.values["index"]=static_cast<std::int64_t>(index3);
for (const auto& [key,value]:records3[index3]) scope3.values["\143\141\162\144\056"+key]=value;
{ auto id4=std::get<std::string>(aot::binary(output.file,Location{6,32},"\053",pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\143\141\162\144\056")},aot::lookup(scope3, output.file,Location{6,34},"\143\141\162\144\056\151\144")));
output.reserve(id4,Location{6,7});
pc::Node node4{id4,"\155\145\164\162\151\143",aot::bounds(output.file,Location{7,17},"\147\162\151\144",{{aot::lookup(scope3, output.file,Location{7,22},"\151\156\144\145\170"),Location{7,22}},{(std::get<bool>(aot::binary(output.file,Location{7,42},"\076\075",aot::lookup(scope3, output.file,Location{7,36},"\167\151\144\164\150"),aot::lookup(scope3, output.file,Location{7,45},"\142\162\145\141\153\160\157\151\156\164"))) ? pc::Value{std::int64_t{3}} : pc::Value{std::int64_t{1}}),Location{7,29}},{aot::lookup(scope3, output.file,Location{7,64},"\155\141\162\147\151\156"),Location{7,64}},{aot::lookup(scope3, output.file,Location{7,72},"\143\141\162\144\137\164\157\160"),Location{7,72}},{aot::lookup(scope3, output.file,Location{7,82},"\147\141\160"),Location{7,82}},{aot::lookup(scope3, output.file,Location{7,87},"\143\141\162\144\137\150\145\151\147\150\164"),Location{7,87}},},output.result.frame.width,output.result.frame.height),"",{},true};
node4.text=std::get<std::string>(aot::binary(output.file,Location{8,33},"\053",aot::binary(output.file,Location{8,26},"\053",aot::lookup(scope3, output.file,Location{8,15},"\143\141\162\144\056\164\151\164\154\145"),pc::Value{std::string("\072\040")}),aot::string(aot::lookup(scope3, output.file,Location{8,42},"\143\141\162\144\056\166\141\154\165\145"))));
node4.value=aot::lookup(scope3, output.file,Location{8,62},"\143\141\162\144\056\166\141\154\165\145");
output.finish(scope3,std::move(node4));}
}}
}
if (std::get<bool>(aot::binary(output.file,Location{12,15},"\075\075",aot::lookup(env, output.file,Location{12,8},"\163\164\141\164\165\163"),pc::Value{std::string("\145\162\162\157\162")}))) {
{ auto id6=std::get<std::string>(pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\145\162\162\157\162")});
output.reserve(id6,Location{13,5});
pc::Node node6{id6,"\145\162\162\157\162",aot::bounds(output.file,Location{13,39},"\163\164\162\145\164\143\150",{{aot::lookup(env, output.file,Location{13,47},"\155\141\162\147\151\156"),Location{13,47}},{pc::Value{std::int64_t{100}},Location{13,55}},{pc::Value{std::int64_t{32}},Location{13,60}},},output.result.frame.width,output.result.frame.height),"",{},true};
node6.text=std::get<std::string>(aot::lookup(env, output.file,Location{13,71},"\143\157\156\156\145\143\164\151\157\156\137\145\162\162\157\162"));
output.finish(env,std::move(node6));}
{ auto id7=std::get<std::string>(pc::Value{std::string("\144\141\163\150\142\157\141\162\144\056\162\145\164\162\171")});
output.reserve(id7,Location{14,5});
pc::Node node7{id7,"\142\165\164\164\157\156",aot::bounds(output.file,Location{14,40},"\146\151\170\145\144",{{aot::lookup(env, output.file,Location{14,46},"\155\141\162\147\151\156"),Location{14,46}},{pc::Value{std::int64_t{156}},Location{14,54}},{pc::Value{std::int64_t{160}},Location{14,59}},{pc::Value{std::int64_t{32}},Location{14,64}},},output.result.frame.width,output.result.frame.height),"",{},true};
output.result.events[id7]="\162\145\164\162\171";
node7.text=std::get<std::string>(pc::Value{std::string("\122\145\164\162\171")});
output.finish(env,std::move(node7));}
}
return std::move(output.result);}
}
