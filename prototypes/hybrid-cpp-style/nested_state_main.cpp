#include "nested_state.hpp"
#include <iostream>
namespace n=graphics_ui::hybrid::nested;
namespace wire=graphics_ui::nested_observation;
namespace pc=graphics_ui::prototype_contract;
void self_test(){
    n::Host host;host.perform(nested_input::events().front().actions.front());auto o=host.owner("main");
    auto retained=o->frame(0,"initial");const auto encoded=wire::bytes(retained);const n::Path p{{"Panel","left"},{"Group","bucket"},{"Counter","alpha"}};
    auto lease=n::Host::capture(o,p);nested_input::Action send;send.payload="none";n::check(host.dispatch(&lease,send)=="sent");
    auto rejects=[&](const std::vector<nested_input::Update>& updates){auto before=wire::bytes(o->snapshot());bool failed=false;try{o->view.mutate([&](auto& m){m.edit(updates);});}catch(const std::exception&){failed=true;}n::check(failed&&before==wire::bytes(o->snapshot()));};
    nested_input::Update u;u.path={{"Panel","left"}};u.op="set_title";u.text=std::string(129,'x');rejects({u});u.op="set_type";u.text="Unknown";rejects({u});u.op="set_initial";u.number=-1;rejects({u});
    u.op="insert";u.parent.clear();u.index=0;u.node=nested_input::initial_tree().front();u.node.type="CounterAlt";rejects({u});u.node.key=std::string(33,'x');rejects({u});u.node.key="bad\x7f";rejects({u});u.node.key=std::string(1,static_cast<char>(0xff));rejects({u});
    u.node={"Panel","deep","Deep",0,true,true,{}};auto* child=&u.node;for(int i=0;i<6;++i){child->children.push_back({"Counter","child","C",0,true,true,{}});child=&child->children.back();}rejects({u});
    u.node={"Panel","many","Many",0,true,true,{}};for(int i=0;i<64;++i)u.node.children.push_back({"Counter","c"+std::to_string(i),"C",0,true,true,{}});rejects({u});
    u.op="move";u.path=p;u.parent={{"Panel","left"},{"Group","bucket"}};u.index=1;o->view.mutate([&](auto& m){m.edit({u});});auto c=n::Host::cell(o,p);n::check(c&&c->count==2&&c->generation==3);u.index=2;rejects({u});
    for(bool generation:{false,true}){
        auto model=n::Model{};if(generation){model.created=n::maximum;model.released=n::maximum-8;}else model.revision=n::maximum;
        graphics_ui::hybrid::View<n::Model> view(std::move(model),o->styles,n::compose);const auto before=wire::bytes(view.model().observe(1));
        u={};u.op=generation?"remount":"set_title";u.path={{"Panel","left"}};u.text="staged";bool rejected=false;
        try{view.mutate([&](auto& m){m.edit({u});});}catch(const std::overflow_error&){rejected=true;}n::check(rejected&&before==wire::bytes(view.model().observe(1)));
    }
    // Invalid external style is rejected atomically and does not invalidate a prepared snapshot.
    o->prepare();const auto prepared=wire::bytes(o->view.record_prepared());const auto sheet=o->styles->snapshot();const auto version=o->styles->revision();
    std::ifstream source(GUI_HYBRID_NESTED_STYLE,std::ios::binary);std::string style((std::istreambuf_iterator<char>(source)),{});
    auto bad=style;const auto start=bad.find("  nested_indent:");const auto end=bad.find('\n',start);bad.erase(start,end-start+1);bool style_rejected=false;
    try{o->styles->reload(bad,"missing-nested-metric.gstyle");}catch(const graphics_ui::hybrid::StyleError&){style_rejected=true;}
    n::check(style_rejected&&o->styles->snapshot()==sheet&&o->styles->revision()==version&&wire::bytes(o->view.record_prepared())==prepared);
    // Retaining the immutable Sheet does not retain the Styles owner.
    auto raw=o->view.handle(n::render_id(p)+".increment");auto moved=std::move(o->view);bool inaccessible=false;
    try{(void)o->view.model();}catch(const std::logic_error&){inaccessible=true;}n::check(inaccessible&&raw.send());o->view=std::move(moved);
    std::weak_ptr<n::Owner> weak=o;std::weak_ptr<graphics_ui::hybrid::Styles> styles=o->styles;o.reset();nested_input::Action destroy;destroy.op="destroy";destroy.owner="main";host.perform(destroy);
    n::check(weak.expired()&&styles.expired()&&lease.owner.expired()&&!raw.send()&&wire::bytes(retained)==encoded);send.payload="bool";send.boolean=true;n::check(host.dispatch(&lease,send)=="rejected-owner");
    n::Lease external;{n::Host scoped;scoped.perform(nested_input::events().front().actions.front());external=n::Host::capture(scoped.owner("main"),p);}n::check(external.owner.expired());
    std::cout<<"Hybrid nested recursive local cells, limits/rollback/overflow, external style rejection, native snapshot binding/move, immutable Frame and weak owner/style teardown passed\n";
}
int main(int argc,char** argv)try{
    if(argc==2&&std::string_view(argv[1])=="--self-test"){self_test();return 0;}n::check(argc==1);n::Host host;std::vector<std::string> steps;std::optional<pc::Frame> retained;std::string retained_bytes;int sequence=0;
    for(const auto& event:nested_input::events()){
        std::vector<wire::Result> results;
        for(const auto& action:event.actions){std::vector<std::string> before;for(const auto& entry:host.owners)before.push_back(wire::bytes(entry.snapshot()));const auto prepares=host.counts->prepares,callbacks=host.counts->callbacks;auto r=host.perform(action);
            if(r.status.starts_with("rejected-")){n::check(r.journal.empty()&&before.size()==host.owners.size());for(std::size_t i=0;i<before.size();++i)n::check(before[i]==wire::bytes(host.owners[i].snapshot()));}
            if(r.status=="rejected-owner"||r.status=="rejected-stale"||r.status=="rejected-hidden")n::check(prepares==host.counts->prepares&&callbacks==host.counts->callbacks);results.push_back(std::move(r));}
        std::ostringstream out;out<<"{\"event\":";pc::detail::string(out,event.event);out<<",\"results\":";pc::detail::array(out,results,[&](const auto& r){wire::result(out,r);});out<<",\"owners\":";
        pc::detail::array(out,host.owners,[&](const auto& entry){wire::owner(out,entry.snapshot());});out<<",\"slots\":";
        pc::detail::array(out,host.slots,[&](const auto& s){out<<"{\"slot\":";pc::detail::string(out,s.slot);out<<",\"status\":";pc::detail::string(out,s.status);out<<",\"token\":";if(s.token)out<<s.token;else out<<"null";out<<'}';});
        out<<",\"frames\":[";bool first=true;for(const auto& entry:host.owners)if(entry.active){if(!first)out<<',';first=false;auto frame=entry.active->frame(sequence,event.event);if(sequence==0&&entry.token==1){retained=frame;retained_bytes=wire::bytes(frame);}out<<"{\"token\":"<<entry.token<<",\"slot\":";pc::detail::string(out,entry.active->snapshot().slot);out<<",\"frame\":";pc::detail::frame(out,frame);out<<'}';}
        out<<"]}";steps.push_back(out.str());++sequence;n::check(wire::bytes(*retained)==retained_bytes);
    }
    for(const auto& entry:host.owners)n::check(!entry.active&&entry.witness.expired()&&entry.style_witness.expired());
    std::cout<<"{\"schema_version\":1,\"case_id\":\"p2-nested-state-lifecycle-v1\",\"origin\":\"native-candidate\",\"mode\":\"hybrid\",\"protocol_sha256\":";pc::detail::string(std::cout,nested_input::protocol_sha256);
    std::cout<<",\"tokens_sha256\":";pc::detail::string(std::cout,graphics_ui::hybrid::input::fixture_sha256.at("fixtures/tokens.json"));std::cout<<",\"style_sha256\":";pc::detail::string(std::cout,GUI_HYBRID_NESTED_STYLE_SHA);
    std::cout<<",\"steps\":";pc::detail::array(std::cout,steps,[&](const auto& s){std::cout<<s;});const auto& c=*host.counts;
    std::cout<<",\"execution\":{\"prepare_calls\":"<<c.prepares<<",\"checkpoint_frames\":"<<c.frames<<",\"callback_calls\":"<<c.callbacks<<",\"successful_callbacks\":"<<c.successful<<",\"native_evaluations\":"<<c.native_evaluations
        <<",\"style_load_attempts\":"<<c.style_attempts<<",\"style_load_successes\":"<<c.style_successes<<",\"style_revisions\":"<<c.style_revisions<<",\"expired_owner_witnesses\":"<<host.owners.size()<<",\"expired_style_witnesses\":"<<host.owners.size()<<",\"retained_frame_unchanged\":true}}\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
