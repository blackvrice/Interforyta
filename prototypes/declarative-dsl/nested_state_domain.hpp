#pragma once
#include "app.hpp"
#include "nested_state_observation.hpp"

namespace graphics_ui::declarative_dsl::nested {
namespace wire = nested_observation;
using Path = nested_input::Path;
using Forest = std::vector<nested_input::Node>;
inline constexpr auto max_value = std::numeric_limits<std::int64_t>::max();
inline void require(bool value) { if (!value) throw std::invalid_argument("Invalid DSL nested update"); }
inline const std::string& text(const Record& row, const std::string& name) { return std::get<std::string>(row.at(name)); }
inline std::int64_t number(const Record& row, const std::string& name) { return std::get<std::int64_t>(row.at(name)); }
inline bool flag(const Record& row, const std::string& name) { return std::get<bool>(row.at(name)); }
inline std::string identity(const Path& p) {
    constexpr char digits[]="0123456789abcdef";
    auto hex=[&](const std::string& s) { std::string out;for(unsigned char c:s){out+=digits[c>>4];out+=digits[c&15];}return out; };
    std::string out="nested"; for(const auto& segment:p)out+='.'+hex(segment.type)+':'+hex(segment.key);return out;
}
inline Path decode(const std::string& id) {
    require(id.starts_with("nested.")); Path out;
    auto unhex=[](std::string_view value) {
        require(value.size()%2==0);std::string result;
        auto digit=[](char c){require((c>='0'&&c<='9')||(c>='a'&&c<='f'));return c<='9'?c-'0':c-'a'+10;};
        for(std::size_t i=0;i<value.size();i+=2)result+=static_cast<char>(digit(value[i])*16+digit(value[i+1]));return result;
    };
    std::size_t start=7;
    while(start<id.size()) {
        auto end=id.find('.',start);if(end==std::string::npos)end=id.size();auto colon=id.find(':',start);require(colon<end);
        out.push_back({unhex(std::string_view(id).substr(start,colon-start)),unhex(std::string_view(id).substr(colon+1,end-colon-1))});start=end+1;
    }
    require(!out.empty());return out;
}
inline bool under(const Path& p,const Path& parent) {
    return p.size()>=parent.size()&&std::equal(parent.begin(),parent.end(),p.begin(),[](const auto& a,const auto& b){return a.type==b.type&&a.key==b.key;});
}
inline void valid_string(const std::string& value,std::size_t bytes,bool empty=false) {
    (void)research::utf8_length(value);require((empty||!value.empty())&&value.size()<=bytes);
    for(unsigned char c:value)require(c>=32&&c!=127);
}
inline void validate_forest(const Forest& roots) {
    std::size_t total=0;
    std::function<void(const Forest&,int)> scan=[&](const auto& nodes,int depth) {
        require(depth<=6);std::set<std::string> keys;
        for(const auto& n:nodes) {
            require(++total<=64&&keys.insert(n.key).second&&n.initial>=0);
            require(n.type=="Panel"||n.type=="Group"||n.type=="Counter"||n.type=="CounterAlt");valid_string(n.key,32);valid_string(n.title,128,true);
            if(!n.children.empty())scan(n.children,depth+1);
        }
    };scan(roots,1);
}
// Blueprint is a typed flat Environment collection; recursive input nodes are transient edit values.
inline void store_forest(Environment& env,const Forest& roots) {
    std::vector<Record> rows;
    std::function<void(const Forest&,std::int64_t)> visit=[&](const auto& nodes,auto depth) {
        for(const auto& n:nodes) {
            rows.push_back({{"type",n.type},{"key",n.key},{"title",n.title},{"initial",n.initial},{"present",n.present},{"visible",n.visible},{"depth",depth}});
            visit(n.children,depth+1);
        }
    };visit(roots,1);env.collections.at("blueprint")=std::move(rows);
}
inline Forest forest(const Environment& env) {
    const auto& rows=env.collections.at("blueprint");std::size_t index=0;
    std::function<Forest(std::int64_t)> read=[&](auto depth) {
        Forest out;
        while(index<rows.size()&&number(rows[index],"depth")==depth) {
            const auto& row=rows[index++];nested_input::Node n{text(row,"type"),text(row,"key"),text(row,"title"),number(row,"initial"),flag(row,"present"),flag(row,"visible"),{}};
            if(index<rows.size()&&number(rows[index],"depth")>depth)n.children=read(depth+1);
            out.push_back(std::move(n));
        }return out;
    };
    auto result=read(1);require(index==rows.size());return result;
}
struct Visit {Path path;const nested_input::Node* node;bool visible;};
inline std::vector<Visit> walk(const Forest& roots,bool postorder=false) {
    std::vector<Visit> result;
    std::function<void(const Forest&,Path,bool)> visit=[&](const auto& nodes,Path parent,bool shown) {
        for(const auto& n:nodes)if(n.present) {
            auto p=parent;p.push_back({n.type,n.key});const bool visible=shown&&n.visible;
            if(!postorder)result.push_back({p,&n,visible});visit(n.children,p,visible);if(postorder)result.push_back({p,&n,visible});
        }
    };visit(roots,{},true);return result;
}
inline std::vector<wire::Journal> journal(const Environment& env) {
    std::vector<wire::Journal> out;for(const auto& row:env.collections.at("journal"))out.push_back({text(row,"kind"),decode(text(row,"path")),number(row,"generation"),number(row,"initial")});return out;
}
inline void reconcile(Environment& env,const Forest& next,const std::vector<Path>& forced={}) {
    const auto previous=forest(env);const auto active=walk(next);const auto& old=env.collections.at("cells");
    std::set<std::string> retained;
    for(const auto& item:active)if(std::none_of(forced.begin(),forced.end(),[&](const auto& p){return under(item.path,p);}))retained.insert(identity(item.path));
    std::map<std::string,Record> old_by_path;for(const auto& row:old)old_by_path.emplace(text(row,"path"),row);
    std::vector<Record> history,rows;
    auto log=[&](const std::string& kind,const std::string& p,std::int64_t generation,std::int64_t initial) {
        history.push_back({{"kind",kind},{"path",p},{"generation",generation},{"initial",initial}});
    };
    for(const auto& item:walk(previous,true)) {
        const auto id=identity(item.path);
        if(!retained.contains(id)) {const auto& row=old_by_path.at(id);log("unmount",id,number(row,"generation"),0);++std::get<std::int64_t>(env.values.at("released"));}
    }
    std::int64_t position=0;
    for(const auto& item:active) {
        const auto id=identity(item.path);Record row;
        if(retained.contains(id)&&old_by_path.contains(id))row=old_by_path.at(id);
        else {
            auto& allocated=std::get<std::int64_t>(env.values.at("created"));if(allocated==max_value)throw std::overflow_error("DSL nested generation overflow");
            row={{"path",id},{"count",item.node->initial},{"generation",++allocated}};log("mount",id,allocated,item.node->initial);
        }
        row["visible"]=item.visible;row["title"]=item.node->title;row["depth"]=static_cast<std::int64_t>(item.path.size()-1);row["position"]=position;
        if(item.visible)++position;rows.push_back(std::move(row));
    }
    env.collections.at("cells")=std::move(rows);env.collections.at("journal")=std::move(history);store_forest(env,next);
    require(number(env.values,"created")-number(env.values,"released")==static_cast<std::int64_t>(env.collections.at("cells").size()));
}
struct Location {Forest* siblings;std::size_t index;nested_input::Node& node() const{return siblings->at(index);}};
inline Location locate(Forest& roots,const Path& path) {
    require(!path.empty());auto* siblings=&roots;
    for(std::size_t i=0;i<path.size();++i) {
        auto it=std::find_if(siblings->begin(),siblings->end(),[&](const auto& n){return n.type==path[i].type&&n.key==path[i].key;});require(it!=siblings->end());
        if(i+1==path.size())return {siblings,static_cast<std::size_t>(it-siblings->begin())};siblings=&it->children;
    }throw std::logic_error("DSL nested path unreachable");
}
inline Forest& children(Forest& roots,const Path& parent){return parent.empty()?roots:locate(roots,parent).node().children;}
inline void edit(Environment& env,const std::vector<nested_input::Update>& updates) {
    auto staged=forest(env);std::vector<Path> force;require(!updates.empty()&&updates.size()<=16);
    for(const auto& u:updates) {
        if(u.op=="reverse"||u.op=="insert") {
            auto& target=children(staged,u.parent);
            if(u.op=="reverse")std::reverse(target.begin(),target.end());
            else{require(u.index>=0&&static_cast<std::size_t>(u.index)<=target.size());target.insert(target.begin()+u.index,u.node);}continue;
        }
        auto location=locate(staged,u.path);auto& node=location.node();
        if(u.op=="move") {
            require(!under(u.parent,u.path));auto moved=std::move(node);location.siblings->erase(location.siblings->begin()+location.index);
            auto& target=children(staged,u.parent);require(u.index>=0&&static_cast<std::size_t>(u.index)<=target.size());target.insert(target.begin()+u.index,std::move(moved));
        }else if(u.op=="erase")location.siblings->erase(location.siblings->begin()+location.index);
        else if(u.op=="set_title")node.title=u.text;
        else if(u.op=="set_type")node.type=u.text;
        else if(u.op=="set_initial")node.initial=u.number;
        else if(u.op=="set_present")node.present=u.flag;
        else if(u.op=="set_visible")node.visible=u.flag;
        else if(u.op=="reset_value"||u.op=="remount") {
            auto& cells=env.collections.at("cells");auto found=std::find_if(cells.begin(),cells.end(),[&](const auto& r){return text(r,"path")==identity(u.path);});require(found!=cells.end());
            if(u.op=="reset_value")(*found)["count"]=node.initial;else force.push_back(u.path);
        }else require(false);
    }
    validate_forest(staged);reconcile(env,staged,force);auto& revision=std::get<std::int64_t>(env.values.at("logical_revision"));
    if(revision==max_value)throw std::overflow_error("DSL nested revision overflow");++revision;
}
inline Environment environment(const std::string& slot="main") {
    Environment env;env.values={{"dark",true},{"width",std::int64_t(1440)},{"height",std::int64_t(900)},
        {"owner_slot",slot},{"created",std::int64_t(0)},{"released",std::int64_t(0)},{"logical_revision",std::int64_t(0)}};
    colors(env);env.collections={{"blueprint",{}},{"cells",{}},{"journal",{}}};const auto roots=nested_input::initial_tree();validate_forest(roots);reconcile(env,roots);return env;
}
inline Schema declaration() {
    Schema s;for(const auto& [key,value]:environment().values)s.values[key]=type_of(value);
    s.collections["blueprint"]={{"type",Type::string},{"key",Type::string},{"title",Type::string},{"initial",Type::integer},{"present",Type::boolean},{"visible",Type::boolean},{"depth",Type::integer}};
    s.collections["cells"]={{"path",Type::string},{"count",Type::integer},{"generation",Type::integer},{"visible",Type::boolean},{"title",Type::string},{"depth",Type::integer},{"position",Type::integer}};
    s.collections["journal"]={{"kind",Type::string},{"path",Type::string},{"generation",Type::integer},{"initial",Type::integer}};return s;
}
struct Counts {std::size_t prepares{},frames{},binding_sends{},callbacks{},successful{};};
struct Mailbox {std::vector<nested_input::Update> updates;};
inline Actions actions(std::weak_ptr<Mailbox> mailbox={},std::shared_ptr<Counts> counts=std::make_shared<Counts>()) {
    Actions result;
    result["increment_nested"]={Type::string,[counts](Environment& env,const pc::Value& value) {
        ++counts->callbacks;auto& cells=env.collections.at("cells");const auto& key=std::get<std::string>(value);
        auto row=std::find_if(cells.begin(),cells.end(),[&](const auto& r){return text(r,"path")==key;});require(row!=cells.end()&&flag(*row,"visible"));
        auto& count=std::get<std::int64_t>(row->at("count"));auto& revision=std::get<std::int64_t>(env.values.at("logical_revision"));
        if(count==max_value||revision==max_value)throw std::overflow_error("DSL nested increment overflow");++count;++revision;++counts->successful;
    }};
    result["mutate_nested"]={Type::null_value,[mailbox](Environment& env,const pc::Value&){auto pending=mailbox.lock();if(!pending)throw std::logic_error("DSL nested mailbox expired");edit(env,pending->updates);}};
    result["clear_nested"]={Type::null_value,[](Environment& env,const pc::Value&){reconcile(env,{});}};
    result["move_nested"]={Type::string,[](Environment& env,const pc::Value& value){env.values.at("owner_slot")=std::get<std::string>(value);}};
    return result;
}
inline wire::Owner observe(const Environment& env,std::int64_t token,bool alive) {
    wire::Owner out;out.token=token;out.alive=alive;out.slot=text(env.values,"owner_slot");out.revision=number(env.values,"logical_revision");
    out.created=number(env.values,"created");out.released=number(env.values,"released");out.tree=forest(env);
    for(const auto& row:env.collections.at("cells"))out.cells.push_back({decode(text(row,"path")),number(row,"count"),number(row,"generation"),flag(row,"visible")});return out;
}
} // namespace graphics_ui::declarative_dsl::nested
