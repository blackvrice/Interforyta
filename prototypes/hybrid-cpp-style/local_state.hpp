#pragma once
#include "app.hpp"
#include "local_state_input.hpp"
#include <array>

namespace graphics_ui::hybrid {
// Candidate C: domain props and private typed UI cells share one transactional owner, not storage with other candidates.
struct LocalModel {
    std::vector<local_input::Prop> props;
    std::vector<local_input::Cell> instances;
    std::int64_t created{}, released{};
    void validate_props() const {
        if (props.size() > 64) throw std::invalid_argument("Hybrid local prop limit");
        std::set<std::string> keys;
        for (const auto& prop : props) {
            if (prop.id.empty() || prop.id.size() > 64 || !keys.insert(prop.id).second || !std::all_of(prop.id.begin(),prop.id.end(),[](unsigned char c) {
                return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
            })) throw std::invalid_argument("Invalid Hybrid local key");
            (void)research::utf8_length(prop.title);
        }
    }
    void validate() const {
        validate_props();
        if (created < 0 || released < 0 || released > created || instances.size() != props.size()*2
            || created-released != static_cast<std::int64_t>(instances.size())) throw std::invalid_argument("Invalid Hybrid local accounting");
        std::set<std::pair<std::string,std::string>> identities; std::set<std::int64_t> generations;
        for (const auto& cell : instances) {
            if ((cell.scope != "left" && cell.scope != "right") || cell.count < 0 || cell.generation <= 0 || cell.generation > created
                || !identities.emplace(cell.scope,cell.key).second || !generations.insert(cell.generation).second
                || std::none_of(props.begin(),props.end(),[&](const auto& prop) { return prop.id == cell.key; })) throw std::invalid_argument("Invalid Hybrid local instance");
        }
    }
    std::int64_t allocate() {
        if (created == std::numeric_limits<std::int64_t>::max()) throw std::overflow_error("Hybrid local generation overflow");
        return ++created;
    }
    void reconcile() {
        validate_props(); std::vector<local_input::Cell> next;
        for (const std::string scope : {"left","right"}) for (const auto& prop : props) {
            auto old = std::find_if(instances.begin(),instances.end(),[&](const auto& cell) { return cell.scope == scope && cell.key == prop.id; });
            if (old != instances.end()) next.push_back(*old); else next.push_back({scope,prop.id,0,allocate()});
        }
        for (const auto& old : instances) if (std::none_of(next.begin(),next.end(),[&](const auto& cell) { return cell.scope == old.scope && cell.key == old.key; })) ++released;
        instances = std::move(next);
    }
    explicit LocalModel(std::vector<local_input::Prop> initial = local_input::items()) : props(std::move(initial)) { reconcile(); validate(); }
    local_input::Cell& cell(const std::string& scope, const std::string& key) {
        auto found = std::find_if(instances.begin(),instances.end(),[&](const auto& item) { return item.scope == scope && item.key == key; });
        if (found == instances.end()) throw std::invalid_argument("Missing Hybrid local instance"); return *found;
    }
    void increment(const std::string& scope, const std::string& key, std::int64_t generation) {
        auto& active = cell(scope,key);
        if (active.generation != generation) throw std::invalid_argument("Stale Hybrid local generation");
        if (active.count == std::numeric_limits<std::int64_t>::max()) throw std::overflow_error("Hybrid local counter overflow");
        ++active.count;
    }
    void reset(const std::string& scope, const std::string& key) {
        auto& active = cell(scope,key); const auto generation = allocate(); active.count = 0; active.generation = generation; ++released;
    }
    void edit(const local_input::Event& event) {
        if (event.op == "reset" || event.op == "reject_missing") { reset(event.scope,event.key); return; }
        auto found = std::find_if(props.begin(),props.end(),[&](const auto& prop) { return prop.id == event.key; });
        if (event.op == "insert" || event.op == "reject_duplicate") {
            if (event.index < 0 || static_cast<std::size_t>(event.index) > props.size()) throw std::invalid_argument("Invalid Hybrid local insertion index");
            props.insert(props.begin()+event.index,{event.key,event.title});
        } else if (event.op == "erase" || event.op == "rename") {
            if (found == props.end()) throw std::invalid_argument("Missing Hybrid local prop");
            if (event.op == "erase") props.erase(found); else found->title = event.title;
        } else if (event.op == "reverse") std::reverse(props.begin(),props.end());
        else if (event.op == "clear") props.clear();
        else throw std::invalid_argument("Unknown Hybrid local mutation");
        reconcile();
    }
};
inline std::vector<Widget<LocalModel>> local_counter(const local_input::Prop& prop, const local_input::Cell& cell, int index, const Sheet& style) {
    const int x = style.metric(cell.scope == "left" ? "local_left_x" : "local_right_x");
    const int y = style.metric("local_row_y")+index*style.metric("local_row_pitch"); const auto prefix = "local."+cell.scope;
    return {widget<LocalModel>(prefix+".counter."+prop.id,"metric",{x,y,style.metric("local_counter_width"),style.metric("local_counter_height")},prop.title+": "+std::to_string(cell.count),cell.count),
            widget<LocalModel>(prefix+".increment."+prop.id,"button",{x+style.metric("local_button_offset"),y,style.metric("local_button_width"),style.metric("line_height")},"Increment",{},true,
                [scope=cell.scope,key=cell.key,generation=cell.generation](auto& model,const auto& value) {
                    (void)input_value<std::monostate>(value); model.increment(scope,key,generation);
                })};
}
inline Description<LocalModel> local_description(const LocalModel& model, const Sheet& style) {
    Description<LocalModel> result{"local_state",1440,900,true,{widget<LocalModel>("local.root","canvas",{0,0,1440,900})}};
    for (const std::string scope : {"left","right"}) {
        int index = 0;
        for (const auto& prop : model.props) {
            auto found = std::find_if(model.instances.begin(),model.instances.end(),[&](const auto& cell) { return cell.scope == scope && cell.key == prop.id; });
            if (found == model.instances.end()) throw std::invalid_argument("Missing Hybrid local projection");
            for (auto& item : local_counter(prop,*found,index++,style)) result.widgets.push_back(std::move(item));
        }
    }
    return result;
}
inline void validate_local_style(const Sheet& sheet) {
    for (const auto& [name,positive] : local_metric_names) { (void)positive; if (!sheet.layout.contains(name)) throw std::invalid_argument("missing local layout."+name); }
    LocalModel model; validate_description(local_description(model,sheet));
    for (const auto& event : local_input::events()) if (event.op == "reverse" || event.op == "rename" || event.op == "reset" || event.op == "erase" || event.op == "insert" || event.op == "clear") {
        model.edit(event); model.validate(); validate_description(local_description(model,sheet));
    }
}
class LocalComponents {
    std::shared_ptr<Styles> styles_;
public:
    View<LocalModel> view;
    explicit LocalComponents(std::vector<local_input::Prop> props = local_input::items(), const std::filesystem::path& path = GUI_HYBRID_LOCAL_STYLE)
        : styles_(std::make_shared<Styles>(path,validate_local_style)), view(LocalModel{std::move(props)},styles_,local_description) {}
    void mutate(const local_input::Event& event) { view.mutate([&](auto& model) { model.edit(event); }); }
    void reset(const std::string& scope, const std::string& key) { view.mutate([&](auto& model) { model.reset(scope,key); }); }
    auto handle(const std::string& scope, const std::string& key) { return view.handle("local."+scope+".increment."+key); }
    std::vector<local_input::Prop> props() const { return view.model().props; }
    std::vector<local_input::Cell> cells() const {
        const auto& model = view.model(); std::vector<local_input::Cell> result;
        for (const std::string scope : {"left","right"}) for (const auto& prop : model.props) {
            auto found = std::find_if(model.instances.begin(),model.instances.end(),[&](const auto& cell) { return cell.scope == scope && cell.key == prop.id; });
            if (found == model.instances.end()) throw std::logic_error("Missing committed Hybrid local cell"); result.push_back(*found);
        }
        return result;
    }
    std::array<std::int64_t,3> stats() const { const auto& model = view.model(); return {model.created,model.released,static_cast<std::int64_t>(model.instances.size())}; }
    pc::Frame frame(int sequence,std::string event) { return view.frame(sequence,std::move(event)); }
    Styles& style() const { if (!styles_) throw std::logic_error("Moved-from Hybrid LocalComponents"); return *styles_; }
};
}
