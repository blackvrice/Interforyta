#pragma once
#include "app.hpp"
#include "nested_state_observation.hpp"
#include <optional>

namespace graphics_ui::hybrid::nested {
namespace wire=nested_observation;
using Path=nested_input::Path;
inline constexpr auto maximum=std::numeric_limits<std::int64_t>::max();
inline void check(bool ok){if(!ok)throw std::invalid_argument("Invalid Hybrid nested update");}
inline bool equal(const Path& a,const Path& b){return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),[](const auto& x,const auto& y){return x.type==y.type&&x.key==y.key;});}
inline bool inside(const Path& child,const Path& root){return child.size()>=root.size()&&std::equal(root.begin(),root.end(),child.begin(),[](const auto& x,const auto& y){return x.type==y.type&&x.key==y.key;});}
inline std::string render_id(const Path& path){
    constexpr char digits[]="0123456789abcdef";std::string result="nested";
    for(const auto& segment:path){result+='.';for(unsigned char c:segment.type){result+=digits[c>>4];result+=digits[c&15];}result+=':';for(unsigned char c:segment.key){result+=digits[c>>4];result+=digits[c&15];}}return result;
}
struct Cell{std::int64_t count{},generation{};bool visible{};};
struct Branch{nested_input::Node props;std::vector<Branch> children;std::optional<Cell> local;};
struct Counts{std::size_t prepares{},frames{},callbacks{},successful{},native_evaluations{},style_attempts{},style_successes{},style_revisions{};};
inline Branch branch(const nested_input::Node& input){Branch b;b.props=input;b.props.children.clear();for(const auto& child:input.children)b.children.push_back(branch(child));return b;}
inline nested_input::Node node(const Branch& b){auto out=b.props;for(const auto& child:b.children)out.children.push_back(node(child));return out;}
struct Mounted{Path path;Cell cell;};
struct Model {
    std::vector<Branch> roots;
    std::int64_t created{},released{},revision{};
    std::string slot;
    std::vector<wire::Journal> journal;
    std::shared_ptr<Counts> counts;
    std::vector<Mounted> mounted(bool post=false)const{
        std::vector<Mounted> out;
        std::function<void(const std::vector<Branch>&,Path)> visit=[&](const auto& children,Path parent){
            for(const auto& b:children)if(b.props.present){auto p=parent;p.push_back({b.props.type,b.props.key});check(b.local.has_value());if(!post)out.push_back({p,*b.local});visit(b.children,p);if(post)out.push_back({p,*b.local});}
        };visit(roots,{});return out;
    }
    void validate()const{
        std::size_t total=0,live=0;std::set<std::int64_t> generations;
        auto text=[](const std::string& value,std::size_t bytes,bool empty=false){(void)research::utf8_length(value);check((empty||!value.empty())&&value.size()<=bytes);for(unsigned char c:value)check(c>=32&&c!=127);};
        std::function<void(const std::vector<Branch>&,int,bool,bool)> visit=[&](const auto& children,int depth,bool present,bool visible){
            check(depth<=6);std::set<std::string> keys;
            for(const auto& b:children){const auto& p=b.props;check(++total<=64&&keys.insert(p.key).second&&p.initial>=0&&p.children.empty());
                check(p.type=="Panel"||p.type=="Group"||p.type=="Counter"||p.type=="CounterAlt");text(p.key,32);text(p.title,128,true);
                const bool mounted=present&&p.present,shown=visible&&p.visible;
                if(mounted){check(b.local.has_value());const auto& c=*b.local;check(c.count>=0&&c.generation>0&&c.generation<=created&&generations.insert(c.generation).second&&c.visible==shown);++live;}else check(!b.local);
                if(!b.children.empty())visit(b.children,depth+1,mounted,shown);
            }
        };visit(roots,1,true,true);check(created>=0&&released>=0&&released<=created&&created-released==static_cast<std::int64_t>(live)&&revision>=0);
    }
    struct Location{std::vector<Branch>* siblings;std::size_t index;Branch& value()const{return siblings->at(index);}};
    Location locate(const Path& p){
        check(!p.empty());auto* children=&roots;
        for(std::size_t i=0;i<p.size();++i){auto found=std::find_if(children->begin(),children->end(),[&](const auto& b){return b.props.type==p[i].type&&b.props.key==p[i].key;});check(found!=children->end());
            if(i+1==p.size())return {children,static_cast<std::size_t>(found-children->begin())};children=&found->children;}
        throw std::logic_error("Hybrid nested path unreachable");
    }
    std::vector<Branch>& children(const Path& p){return p.empty()?roots:locate(p).value().children;}
    void commit(const std::vector<Mounted>& old,const std::vector<Mounted>& oldpost,const std::vector<Path>& force={}){
        struct Item{Path path;Branch* branch;bool visible;};std::vector<Item> active;
        std::function<void(std::vector<Branch>&,Path,bool,bool)> visit=[&](auto& children,Path parent,bool present,bool visible){
            for(auto& b:children){b.local.reset();auto p=parent;p.push_back({b.props.type,b.props.key});bool alive=present&&b.props.present,shown=visible&&b.props.visible;
                if(alive)active.push_back({p,&b,shown});visit(b.children,p,alive,shown);}
        };visit(roots,{},true,true);journal.clear();
        auto forced=[&](const Path& p){return std::any_of(force.begin(),force.end(),[&](const auto& root){return inside(p,root);});};
        for(const auto& previous:oldpost)if(forced(previous.path)||std::none_of(active.begin(),active.end(),[&](const auto& a){return equal(a.path,previous.path);})){
            journal.push_back({"unmount",previous.path,previous.cell.generation,0});++released;
        }
        for(auto& a:active){const auto previous=std::find_if(old.begin(),old.end(),[&](const auto& p){return equal(a.path,p.path);});Cell cell;
            if(previous!=old.end()&&!forced(a.path))cell=previous->cell;
            else{if(created==maximum)throw std::overflow_error("Hybrid nested generation overflow");cell={a.branch->props.initial,++created,a.visible};journal.push_back({"mount",a.path,cell.generation,cell.count});}
            cell.visible=a.visible;a.branch->local=cell;
        }
    }
    explicit Model(std::string name="main",std::shared_ptr<Counts> stats=std::make_shared<Counts>()):slot(std::move(name)),counts(std::move(stats)){
        for(const auto& input:nested_input::initial_tree())roots.push_back(branch(input));commit({},{});validate();
    }
    void edit(const std::vector<nested_input::Update>& updates){
        check(!updates.empty()&&updates.size()<=16);auto old=mounted();const auto oldpost=mounted(true);std::vector<Path> forced;
        for(const auto& u:updates){
            if(u.op=="reverse"||u.op=="insert"){auto& target=children(u.parent);if(u.op=="reverse")std::reverse(target.begin(),target.end());else{check(u.index>=0&&static_cast<std::size_t>(u.index)<=target.size());target.insert(target.begin()+u.index,branch(u.node));}continue;}
            auto location=locate(u.path);auto& b=location.value();
            if(u.op=="move"){check(!inside(u.parent,u.path));auto moved=std::move(b);location.siblings->erase(location.siblings->begin()+location.index);auto& target=children(u.parent);check(u.index>=0&&static_cast<std::size_t>(u.index)<=target.size());target.insert(target.begin()+u.index,std::move(moved));}
            else if(u.op=="erase")location.siblings->erase(location.siblings->begin()+location.index);
            else if(u.op=="set_type")b.props.type=u.text;else if(u.op=="set_title")b.props.title=u.text;else if(u.op=="set_initial")b.props.initial=u.number;
            else if(u.op=="set_present")b.props.present=u.flag;else if(u.op=="set_visible")b.props.visible=u.flag;
            else if(u.op=="remount"||u.op=="reset_value"){auto previous=std::find_if(old.begin(),old.end(),[&](const auto& item){return equal(item.path,u.path);});check(previous!=old.end());if(u.op=="remount")forced.push_back(u.path);else previous->cell.count=b.props.initial;}
            else check(false);
        }
        commit(old,oldpost,forced);validate();if(revision==maximum)throw std::overflow_error("Hybrid nested revision overflow");++revision;
    }
    void increment(const Path& p,std::int64_t generation){auto& b=locate(p).value();check(b.local&&b.local->generation==generation&&b.local->visible);
        if(b.local->count==maximum||revision==maximum)throw std::overflow_error("Hybrid nested counter overflow");++b.local->count;++revision;
    }
    void clear(){const auto old=mounted(),post=mounted(true);roots.clear();commit(old,post);}
    wire::Owner observe(std::int64_t token,bool alive=true)const{
        wire::Owner out;out.token=token;out.alive=alive;out.slot=slot;out.revision=revision;out.created=created;out.released=released;
        for(const auto& b:roots)out.tree.push_back(node(b));for(const auto& item:mounted())out.cells.push_back({item.path,item.cell.count,item.cell.generation,item.cell.visible});return out;
    }
};
inline Description<Model> compose(const Model& model,const Sheet& sheet){
    Description<Model> out{"nested_state",1440,900,true,{widget<Model>("nested.root","canvas",{0,0,1440,900})}};
    out.widgets.push_back(widget<Model>("nested.owner","label",{sheet.metric("margin"),sheet.metric("nested_owner_y"),sheet.metric("nested_owner_width"),sheet.metric("line_height")},"Owner: "+model.slot));
    int index=0;for(const auto& cell:model.mounted())if(cell.cell.visible){
        // Props are read from the actual committed recursive model, independently of the observation DTO.
        const std::vector<Branch>* list=&model.roots;const Branch* found=nullptr;
        for(const auto& s:cell.path){auto it=std::find_if(list->begin(),list->end(),[&](const auto& b){return b.props.type==s.type&&b.props.key==s.key;});check(it!=list->end());found=&*it;list=&found->children;}
        const int x=sheet.metric("margin")+(static_cast<int>(cell.path.size())-1)*sheet.metric("nested_indent"),y=sheet.metric("nested_first_y")+index++*sheet.metric("nested_pitch");const auto id=render_id(cell.path);
        out.widgets.push_back(widget<Model>(id+".counter","metric",{x,y,sheet.metric("nested_counter_width"),sheet.metric("nested_counter_height")},found->props.title+": "+std::to_string(cell.cell.count),cell.cell.count));
        out.widgets.push_back(widget<Model>(id+".increment","button",{x+sheet.metric("nested_button_offset"),y,sheet.metric("nested_button_width"),sheet.metric("line_height")},"Increment",{},true,
            [p=cell.path,generation=cell.cell.generation](Model& m,const pc::Value& value){++m.counts->callbacks;(void)input_value<std::monostate>(value);m.increment(p,generation);++m.counts->successful;}));
    }return out;
}
inline void validate_sheet(const Sheet& sheet){for(const auto& [key,positive]:nested_metric_names){(void)positive;check(sheet.layout.contains(key));}validate_description(compose(Model{},sheet));}
struct Owner{
    std::int64_t token;std::shared_ptr<Counts> counts;std::shared_ptr<Styles> styles;View<Model> view;
    Owner(std::int64_t id,const std::string& name,std::shared_ptr<Counts> stats):token(id),counts(std::move(stats)),styles(std::make_shared<Styles>(GUI_HYBRID_NESTED_STYLE,validate_sheet)),view(Model{name,counts},styles,compose){}
    ~Owner(){counts->native_evaluations+=view.frames();counts->style_attempts+=styles->attempts();counts->style_successes+=styles->successes();counts->style_revisions+=styles->revision();}
    void prepare(int sequence=0,const std::string& event="binding_prepare"){++counts->prepares;view.prepare(sequence,event);}
    pc::Frame frame(int sequence,const std::string& event){prepare(sequence,event);++counts->frames;return view.record_prepared();}
    wire::Owner snapshot()const{return view.model().observe(token);}
};
struct Lease{std::weak_ptr<Owner> owner;Path path;std::int64_t generation{};};
struct Entry{std::int64_t token;std::shared_ptr<Owner> active;std::weak_ptr<Owner> witness;std::weak_ptr<Styles> style_witness;wire::Owner retired;wire::Owner snapshot()const{return active?active->snapshot():retired;}};
class Host{
public:
    std::vector<Entry> owners;std::vector<wire::Slot> slots{{"main"},{"peer"},{"moved"}};std::map<std::string,Lease> saved;std::shared_ptr<Counts> counts=std::make_shared<Counts>();
    wire::Slot& slot(const std::string& name){auto it=std::find_if(slots.begin(),slots.end(),[&](const auto& s){return s.slot==name;});check(it!=slots.end());return *it;}
    std::shared_ptr<Owner> owner(const std::string& name){const auto& s=slot(name);return s.status=="active"?owners.at(static_cast<std::size_t>(s.token-1)).active:nullptr;}
    static std::optional<Cell> cell(const std::shared_ptr<Owner>& owner,const Path& path){for(const auto& item:owner->view.model().mounted())if(equal(item.path,path))return item.cell;return {};}
    static Lease capture(const std::shared_ptr<Owner>& o,const Path& p){const auto c=cell(o,p);return {o,p,c?c->generation:0};}
    std::string dispatch(const Lease* lease,const nested_input::Action& a){
        if(!lease)return "rejected-stale";auto o=lease->owner.lock();if(!o)return "rejected-owner";const auto c=cell(o,lease->path);
        if(!c||c->generation!=lease->generation)return "rejected-stale";if(!c->visible)return "rejected-hidden";o->prepare();
        try{if(!o->view.handle(render_id(lease->path)+".increment").send(a.payload=="bool"?pc::Value(a.boolean):pc::Value{}))throw std::logic_error("Current Hybrid nested binding missing");return "sent";}
        catch(const std::invalid_argument&){return "rejected-type";}catch(const std::overflow_error&){return "rejected-overflow";}
    }
    wire::Result perform(const nested_input::Action& a){
        wire::Result r{a.op};auto o=a.owner.empty()?nullptr:owner(a.owner);
        if(a.op=="create"){if(o)r.status="rejected-owner";else{const auto token=static_cast<std::int64_t>(owners.size()+1);o=std::make_shared<Owner>(token,a.owner,counts);r.journal=o->view.model().journal;owners.push_back({token,o,o,o->styles,{}});slot(a.owner)={a.owner,"active",token};}}
        else if(a.op=="send_saved"){auto lease=saved.find(a.lease);r.status=dispatch(lease==saved.end()?nullptr:&lease->second,a);}
        else if(!o)r.status="rejected-owner";
        else if(a.op=="transaction"){try{o->view.mutate([&](Model& m){m.edit(a.updates);});r.journal=o->view.model().journal;}catch(const std::overflow_error&){r.status="rejected-overflow";}catch(const std::invalid_argument&){r.status="rejected-update";}}
        else if(a.op=="send"||a.op=="capture"){auto lease=capture(o,a.path);const auto c=cell(o,a.path);if(a.op=="send")r.status=dispatch(c?&lease:nullptr,a);else if(!c)r.status="rejected-stale";else if(!c->visible)r.status="rejected-hidden";else{saved.insert_or_assign(a.lease,std::move(lease));r.status="saved";}}
        else if(a.op=="move_owner"){if(slot(a.to).status=="active")r.status="rejected-owner";else{o->view.mutate([&](Model& m){m.slot=a.to;});slot(a.owner)={a.owner,"moved-from",o->token};slot(a.to)={a.to,"active",o->token};}}
        else if(a.op=="destroy"){o->view.mutate([](Model& m){m.clear();});r.journal=o->view.model().journal;auto& entry=owners.at(static_cast<std::size_t>(o->token-1));entry.retired=o->snapshot();entry.retired.alive=false;slot(a.owner)={a.owner,"destroyed",o->token};entry.active.reset();o.reset();check(entry.witness.expired()&&entry.style_witness.expired());}
        else check(false);return r;
    }
};
} // namespace graphics_ui::hybrid::nested
