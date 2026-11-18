#pragma once
#include "recording.hpp"
#include "pure_layout_input.hpp"
#include <functional>
#include <limits>
#include <memory>
#include <tuple>
#include <algorithm>
#include <set>

// Isolated layout research. Not used by the independent authoring candidates or product Core.
namespace graphics_ui::pure_layout {
namespace input=pure_layout_input;
namespace pc=prototype_contract;
inline void require(bool ok){if(!ok)throw std::invalid_argument("Invalid pure layout input");}
struct Node;
using Tree=std::shared_ptr<const Node>;
struct Node{
    std::string id;std::int64_t version{};std::string kind,text;bool visible=true;
    int padding{},gap{},min_width=input::min_width,max_width=input::max_width;bool wrap=true;std::vector<Tree> children;
};
inline Tree leaf(std::string id,std::string text,bool wrap=true){auto n=std::make_shared<Node>();n->id=std::move(id);n->kind="leaf";n->text=std::move(text);n->padding=input::leaf_padding;n->wrap=wrap;return n;}
inline Tree card(const std::string& index){
    const auto id="item-"+index;auto row=std::make_shared<Node>();row->id=id+".row";row->kind="row";row->gap=input::row_gap;
    row->children={leaf(id+".value","Value "+index),leaf(id+".button","Open",false)};
    auto n=std::make_shared<Node>();n->id=id;n->kind="column";n->padding=input::card_padding;n->gap=input::card_gap;n->children={leaf(id+".title","Card "+index+" 한글"),row};return n;
}
inline Tree initial(int size){
    require(size==8||size==32||size==128);auto root=std::make_shared<Node>();root->id="root";root->kind="grid";root->wrap=false;root->padding=input::root_padding;root->gap=input::root_gap;
    for(int i=0;i<size;++i)root->children.push_back(card(std::to_string(i)));return root;
}
inline void validate(const Tree& root){
    std::set<std::string> ids;std::size_t total=0;
    std::function<void(const Tree&,int)> visit=[&](const Tree& n,int depth){
        require(n&&depth<=8&&++total<=1024&&!n->id.empty()&&n->id.size()<=64&&ids.insert(n->id).second&&n->version>=0);
        require(n->kind=="leaf"||n->kind=="row"||n->kind=="column"||n->kind=="grid");require(n->kind!="leaf"||n->children.empty());
        require(n->padding>=0&&n->padding<=64&&n->gap>=0&&n->gap<=64&&n->min_width>=1&&n->min_width<=n->max_width&&n->max_width<=65536&&n->text.size()<=4096);
        (void)research::utf8_length(n->text);(void)research::utf8_length(n->id);for(const auto& c:n->children)visit(c,depth+1);
    };visit(root,1);
}
inline Tree change(const Tree& current,const std::string& id,const std::function<void(Node&)>& edit){
    if(current->id==id){auto next=std::make_shared<Node>(*current);if(next->version==std::numeric_limits<std::int64_t>::max())throw std::overflow_error("Layout version overflow");++next->version;edit(*next);return next;}
    for(std::size_t i=0;i<current->children.size();++i){auto child=change(current->children[i],id,edit);if(child!=current->children[i]){
        auto next=std::make_shared<Node>(*current);if(next->version==std::numeric_limits<std::int64_t>::max())throw std::overflow_error("Layout version overflow");++next->version;next->children[i]=std::move(child);return next;
    }}return current;
}
inline std::string mutate(Tree& root,int& width,const std::string& event,int size){
    auto next=root;std::string target;
    if(event=="change_title"){target="item-"+std::to_string(size-1)+".title";next=change(root,target,[](Node& n){n.text=input::long_title;});}
    else if(event=="hide"||event=="show"){target="item-2";next=change(root,target,[&](Node& n){n.visible=event=="show";});}
    else if(event=="reverse")next=change(root,"root",[](Node& n){std::reverse(n.children.begin(),n.children.end());});
    else if(event=="change_gap")next=change(root,"root",[](Node& n){n.gap=14;});
    else if(event=="change_padding"){target="item-0";next=change(root,target,[](Node& n){n.padding=12;});}
    else if(event=="reject_gap"){
        next=change(root,"root",[](Node& n){n.gap=-1;});bool rejected=false;try{validate(next);}catch(const std::invalid_argument&){rejected=true;}require(rejected);return "rejected-update";
    }
    else if(event=="append")next=change(root,"root",[](Node& n){n.children.push_back(card("added"));});
    else if(event=="erase")next=change(root,"root",[](Node& n){auto it=std::find_if(n.children.begin(),n.children.end(),[](const auto& c){return c->id=="item-added";});require(it!=n.children.end());n.children.erase(it);});
    else if(event=="narrow")width=input::narrow_width;else if(event=="wide")width=input::wide_width;
    else require(event=="initial"||event=="idle"||event=="narrow_idle");
    if(!target.empty())require(next!=root);validate(next);root=std::move(next);return "committed";
}
struct Measurement;
struct ChildPlacement{std::string id;int x{},y{};std::shared_ptr<const Measurement> measure;};
struct Measurement{int width{},height{};std::vector<ChildPlacement> children;};
struct Box{std::string id;pc::Rect bounds;};
struct Counts{std::size_t requests{},measured{},hits{},pruned{},placed{};};
class Layout{
    struct Entry{std::weak_ptr<const Node> source;std::shared_ptr<const Measurement> result;};
    using Key=std::tuple<std::string,std::int64_t,int>;
    std::map<Key,Entry> cache_;
public:
    Counts counts;
    void prune(){
        for(auto it=cache_.begin();it!=cache_.end();)if(it->second.source.expired()){
#ifdef GUI_PURE_LAYOUT_COUNTS
            ++counts.pruned;
#endif
            it=cache_.erase(it);
        }else ++it;
    }
    std::size_t entries()const{return cache_.size();}
    void clear(){cache_.clear();}
    std::shared_ptr<const Measurement> measure(const Tree& n,int available){
        require(available>0&&available<=65536);
#ifdef GUI_PURE_LAYOUT_COUNTS
        ++counts.requests;
#endif
#ifdef GUI_PURE_LAYOUT_CACHED
        const Key key{n->id,n->version,available};
        if(auto it=cache_.find(key);it!=cache_.end()&&it->second.source.lock()==n){
#ifdef GUI_PURE_LAYOUT_COUNTS
            ++counts.hits;
#endif
            return it->second.result;
        }
#endif
#ifdef GUI_PURE_LAYOUT_COUNTS
        ++counts.measured;
#endif
        auto out=std::make_shared<Measurement>();out->width=std::clamp(available,n->min_width,n->max_width);const int inner=std::max(1,out->width-2*n->padding);
        if(n->kind=="leaf"){
            const int intrinsic=static_cast<int>(research::utf8_length(n->text))*input::glyph_width;
            const int lines=n->wrap?std::max(1,(intrinsic+inner-1)/inner):1;out->height=2*n->padding+input::line_height*lines;
        }else{
            std::vector<Tree> visible;for(const auto& child:n->children)if(child->visible)visible.push_back(child);
            const int columns=n->kind=="column"?1:n->kind=="row"?std::max(1,static_cast<int>(visible.size())):out->width>=input::breakpoint?input::wide_columns:input::narrow_columns;
            const int usable=std::max(columns,inner-n->gap*(columns-1)),base=usable/columns,remainder=usable%columns;
            int y=n->padding;
            for(std::size_t start=0;start<visible.size();start+=columns){int x=n->padding,row_height=0;
                for(int col=0;col<columns&&start+col<visible.size();++col){const int slot=base+int(col<remainder);auto child=measure(visible[start+col],slot);row_height=std::max(row_height,child->height);
                    out->children.push_back({visible[start+col]->id,x,y,std::move(child)});x+=slot+n->gap;}
                y+=row_height;if(start+columns<visible.size())y+=n->gap;
            }out->height=y+n->padding;
        }
#ifdef GUI_PURE_LAYOUT_CACHED
        cache_[key]={n,out};
#endif
        return out;
    }
    void place(const Tree& n,const Measurement& m,int x,int y,std::vector<Box>& output){
#ifdef GUI_PURE_LAYOUT_COUNTS
        ++counts.placed;
#endif
        output.push_back({n->id,{x,y,m.width,m.height}});
        for(const auto& c:m.children){auto child=std::find_if(n->children.begin(),n->children.end(),[&](const auto& node){return node->id==c.id;});require(child!=n->children.end());place(*child,*c.measure,x+c.x,y+c.y,output);}
    }
};
} // namespace graphics_ui::pure_layout
