#include "nested_state.hpp"
#include <iostream>
namespace d=graphics_ui::declarative_dsl;
namespace n=d::nested;
namespace wire=graphics_ui::nested_observation;
namespace pc=graphics_ui::prototype_contract;

void self_test() {
    n::Host host;host.perform(nested_input::events().front().actions.front());auto o=host.owner("main");
    const auto retained=o->frame(0,"initial");const auto encoded=wire::bytes(retained);
    const n::Path p{{"Panel","left"},{"Group","bucket"},{"Counter","alpha"}};auto lease=n::Host::capture(o,p);
    nested_input::Action send;send.payload="none";n::require(host.dispatch(&lease,send)=="sent");
    auto rejects=[&](const std::vector<nested_input::Update>& edits) {
        const auto before=wire::bytes(o->snapshot());o->mailbox->updates=edits;bool rejected=false;
        try{o->session.act("mutate_nested");}catch(const std::exception&){rejected=true;}
        n::require(rejected&&wire::bytes(o->snapshot())==before);o->mailbox->updates.clear();
    };
    nested_input::Update u;u.path={{"Panel","left"}};u.op="set_title";u.text=std::string(129,'x');rejects({u});
    u.op="set_initial";u.number=-1;rejects({u});u.op="set_type";u.text="Invalid";rejects({u});
    u.op="insert";u.parent.clear();u.index=0;u.node=nested_input::initial_tree().front();u.node.type="CounterAlt";rejects({u});
    u.node.key=std::string(33,'x');rejects({u});u.node.key=std::string(1,static_cast<char>(0xff));rejects({u});u.node.key="bad\x7f";rejects({u});
    u.node={"Panel","deep","Deep",0,true,true,{}};auto* child=&u.node;
    for(int i=0;i<6;++i){child->children.push_back({"Counter","child","Child",0,true,true,{}});child=&child->children.back();}rejects({u});
    u.node={"Panel","many","Many",0,true,true,{}};
    for(int i=0;i<64;++i)u.node.children.push_back({"Counter","c"+std::to_string(i),"C",0,true,true,{}});rejects({u});
    u.op="move";u.path=p;u.parent={{"Panel","left"},{"Group","bucket"}};u.index=1;o->mailbox->updates={u};o->session.act("mutate_nested");
    const auto* cell=n::Host::cell(o,n::identity(p));n::require(n::number(*cell,"count")==2&&n::number(*cell,"generation")==3);
    u.index=2;rejects({u});
    // Force overflow only in self-test data, then dispatch through real Session action staging.
    for(bool generation:{false,true}) {
        auto env=n::environment();env.values.at(generation?"created":"logical_revision")=n::max_value;
        if(generation)env.values.at("released")=n::max_value-8;
        auto mailbox=std::make_shared<n::Mailbox>();auto stats=std::make_shared<n::Counts>();auto session=n::make_session(env,mailbox,stats);
        u={};u.op=generation?"remount":"set_title";u.path={{"Panel","left"}};u.text="staged";mailbox->updates={u};
        const auto before=wire::bytes(n::observe(session.environment(),1,true));bool failed=false;
        try{session.act("mutate_nested");}catch(const std::overflow_error&){failed=true;}
        n::require(failed&&wire::bytes(n::observe(session.environment(),1,true))==before);
    }
    o->prepare();auto raw=o->session.handle(n::identity(p)+".increment");auto moved=std::move(o->session);
    bool inaccessible=false;try{(void)o->session.environment();}catch(const std::logic_error&){inaccessible=true;}
    n::require(inaccessible&&raw.send());o->session=std::move(moved);
    std::weak_ptr<n::Owner> weak=o;std::weak_ptr<n::Mailbox> mailbox=o->mailbox;o.reset();
    nested_input::Action destroy;destroy.op="destroy";destroy.owner="main";host.perform(destroy);
    n::require(weak.expired()&&mailbox.expired()&&lease.owner.expired()&&!raw.send()&&wire::bytes(retained)==encoded);
    send.payload="bool";send.boolean=true;n::require(host.dispatch(&lease,send)=="rejected-owner");
    n::Lease external;
    {n::Host scoped;scoped.perform(nested_input::events().front().actions.front());external=n::Host::capture(scoped.owner("main"),p);}
    n::require(external.owner.expired());
    // Explicit schema accepts initially empty private rows, rejects wrong row shape before evaluation.
    auto empty=n::environment();n::reconcile(empty,{});auto box=std::make_shared<n::Mailbox>();auto stats=std::make_shared<n::Counts>();
    auto empty_session=n::make_session(empty,box,stats);n::require(empty_session.frame(0,"empty").nodes.size()==2);
    empty.collections.at("cells").push_back({{"path",std::string("wrong")}});bool schema_rejected=false;
    try{auto invalid=n::make_session(empty,box,stats);(void)invalid;}catch(const d::Diagnostic& error){schema_rejected=error.code=="E_BIND"||error.code=="E_TYPE";}
    n::require(schema_rejected);
    std::cout<<"DSL nested schema/empty rows, limits, staged rollback/overflow, move, actual action binding, immutable Frame and weak owner/mailbox teardown passed\n";
}

int main(int argc,char** argv)try {
    if(argc==2&&std::string_view(argv[1])=="--self-test"){self_test();return 0;}
    n::require(argc==1);d::execution_counters={};d::scope_counters={};n::Host host;std::vector<std::string> steps;
    std::optional<pc::Frame> retained;std::string retained_bytes;int sequence=0;
    for(const auto& event:nested_input::events()) {
        std::vector<wire::Result> results;
        for(const auto& action:event.actions) {
            std::vector<std::string> before;for(const auto& entry:host.owners)before.push_back(wire::bytes(entry.snapshot()));
            const auto prepares=host.counts->prepares,bindings=host.counts->binding_sends,callbacks=host.counts->callbacks;auto r=host.perform(action);
            if(r.status.starts_with("rejected-")) {
                n::require(r.journal.empty()&&before.size()==host.owners.size());
                for(std::size_t i=0;i<before.size();++i)n::require(before[i]==wire::bytes(host.owners[i].snapshot()));
            }
            if(r.status=="rejected-owner"||r.status=="rejected-hidden"||r.status=="rejected-stale")
                n::require(prepares==host.counts->prepares&&bindings==host.counts->binding_sends&&callbacks==host.counts->callbacks);
            results.push_back(std::move(r));
        }
        std::ostringstream out;out<<"{\"event\":";pc::detail::string(out,event.event);out<<",\"results\":";
        pc::detail::array(out,results,[&](const auto& r){wire::result(out,r);});out<<",\"owners\":";
        pc::detail::array(out,host.owners,[&](const auto& entry){wire::owner(out,entry.snapshot());});out<<",\"slots\":";
        pc::detail::array(out,host.slots,[&](const auto& s){out<<"{\"slot\":";pc::detail::string(out,s.slot);out<<",\"status\":";pc::detail::string(out,s.status);out<<",\"token\":";if(s.token)out<<s.token;else out<<"null";out<<'}';});
        out<<",\"frames\":[";bool first=true;
        for(const auto& entry:host.owners)if(entry.active) {
            if(!first)out<<',';first=false;auto frame=entry.active->frame(sequence,event.event);
            if(sequence==0&&entry.token==1){retained=frame;retained_bytes=wire::bytes(frame);}
            out<<"{\"token\":"<<entry.token<<",\"slot\":";pc::detail::string(out,entry.active->snapshot().slot);out<<",\"frame\":";pc::detail::frame(out,frame);out<<'}';
        }
        out<<"]}";steps.push_back(out.str());++sequence;n::require(wire::bytes(*retained)==retained_bytes);
    }
    for(const auto& entry:host.owners)n::require(!entry.active&&entry.witness.expired());
    std::cout<<"{\"schema_version\":1,\"case_id\":\"p2-nested-state-lifecycle-v1\",\"origin\":\"native-candidate\",\"mode\":";
    pc::detail::string(std::cout,GUI_NESTED_MODE);std::cout<<",\"protocol_sha256\":";pc::detail::string(std::cout,nested_input::protocol_sha256);
    std::cout<<",\"tokens_sha256\":";pc::detail::string(std::cout,d::input::fixture_sha256.at("fixtures/tokens.json"));
    std::cout<<",\"dsl_source_sha256\":";pc::detail::string(std::cout,GUI_NESTED_DSL_SOURCE_SHA);
    std::cout<<",\"steps\":";pc::detail::array(std::cout,steps,[&](const auto& s){std::cout<<s;});
    const auto& c=*host.counts;const auto& e=d::execution_counters;const auto& s=d::scope_counters;
    std::cout<<",\"execution\":{\"prepare_calls\":"<<c.prepares<<",\"checkpoint_frames\":"<<c.frames<<",\"binding_sends\":"<<c.binding_sends<<",\"action_callbacks\":"<<c.callbacks
        <<",\"successful_callbacks\":"<<c.successful<<",\"frontend_calls\":"<<e.frontend_calls<<",\"interpreted_evaluations\":"<<e.interpreted_frames<<",\"compiled_evaluations\":"<<e.compiled_frames
        <<",\"shared_scopes\":"<<(d::shared_scopes?"true":"false")<<",\"scope_forks\":"<<s.forks<<",\"deep_environment_copies\":"<<s.deep_environment_copies
        <<",\"collection_records_copied\":"<<s.collection_records_copied<<",\"expired_owner_witnesses\":"<<host.owners.size()<<",\"retained_frame_unchanged\":true}}\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
