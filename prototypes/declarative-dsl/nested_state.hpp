#pragma once
#include "nested_state_domain.hpp"
#ifdef GUI_DSL_AOT
#include "generated_renderers.hpp"
#else
#include "authoring_source.hpp"
#endif

namespace graphics_ui::declarative_dsl::nested {
inline Session make_session(Environment env,const std::shared_ptr<Mailbox>& mailbox,const std::shared_ptr<Counts>& stats) {
    return Session(
#ifdef GUI_DSL_AOT
        generated::compiled_nested_state(),
#else
        authoring_source::nested_state,"nested_state.gui",
#endif
        std::move(env),declaration(),actions(mailbox,stats));
}
struct Owner {
    std::int64_t token;
    std::shared_ptr<Mailbox> mailbox=std::make_shared<Mailbox>();
    Session session;
    std::shared_ptr<Counts> counts;
    Owner(std::int64_t id,const std::string& slot,std::shared_ptr<Counts> stats)
        :token(id),session(make_session(environment(slot),mailbox,stats)),counts(std::move(stats)){}
    void prepare(int sequence=0,const std::string& event="binding_prepare"){++counts->prepares;session.prepare(sequence,event);}
    pc::Frame frame(int sequence,const std::string& event){prepare(sequence,event);++counts->frames;return session.record_prepared();}
    wire::Owner snapshot() const{return observe(session.environment(),token,true);}
};
struct Lease {std::weak_ptr<Owner> owner;std::string identity;std::int64_t generation{};};
struct Entry {
    std::int64_t token;
    std::shared_ptr<Owner> active;
    std::weak_ptr<Owner> witness;
    wire::Owner retired;
    wire::Owner snapshot() const{return active?active->snapshot():retired;}
};
class Host {
public:
    std::vector<Entry> owners;
    std::vector<wire::Slot> slots{{"main"},{"peer"},{"moved"}};
    std::map<std::string,Lease> saved;
    std::shared_ptr<Counts> counts=std::make_shared<Counts>();
    wire::Slot& slot(const std::string& name){auto found=std::find_if(slots.begin(),slots.end(),[&](const auto& s){return s.slot==name;});require(found!=slots.end());return *found;}
    std::shared_ptr<Owner> owner(const std::string& name){const auto& s=slot(name);return s.status=="active"?owners.at(static_cast<std::size_t>(s.token-1)).active:nullptr;}
    static const Record* cell(const std::shared_ptr<Owner>& o,const std::string& key) {
        const auto& rows=o->session.environment().collections.at("cells");auto found=std::find_if(rows.begin(),rows.end(),[&](const auto& row){return text(row,"path")==key;});return found==rows.end()?nullptr:&*found;
    }
    static Lease capture(const std::shared_ptr<Owner>& o,const Path& p){auto key=identity(p);const auto* row=cell(o,key);return {o,key,row?number(*row,"generation"):0};}
    std::string dispatch(const Lease* lease,const nested_input::Action& a) {
        if(!lease)return "rejected-stale";auto o=lease->owner.lock();if(!o)return "rejected-owner";
        const auto* row=cell(o,lease->identity);if(!row||number(*row,"generation")!=lease->generation)return "rejected-stale";
        if(!flag(*row,"visible"))return "rejected-hidden";
        o->prepare();++counts->binding_sends;
        try {
            if(!o->session.handle(lease->identity+".increment").send(a.payload=="bool"?pc::Value(a.boolean):pc::Value{}))throw std::logic_error("Current DSL nested binding missing");
            return "sent";
        }catch(const Diagnostic& error){if(error.code!="E_INPUT")throw;return "rejected-type";}
        catch(const std::overflow_error&){return "rejected-overflow";}
    }
    wire::Result perform(const nested_input::Action& a) {
        wire::Result r{a.op};auto o=a.owner.empty()?nullptr:owner(a.owner);
        if(a.op=="create") {
            if(o)r.status="rejected-owner";
            else {
                const auto token=static_cast<std::int64_t>(owners.size()+1);o=std::make_shared<Owner>(token,a.owner,counts);
                r.journal=journal(o->session.environment());owners.push_back({token,o,o,{}});slot(a.owner)={a.owner,"active",token};
            }
        }else if(a.op=="send_saved") {
            auto lease=saved.find(a.lease);r.status=dispatch(lease==saved.end()?nullptr:&lease->second,a);
        }else if(!o)r.status="rejected-owner";
        else if(a.op=="transaction") {
            o->mailbox->updates=a.updates;
            try{o->session.act("mutate_nested");r.journal=journal(o->session.environment());}
            catch(const std::overflow_error&){r.status="rejected-overflow";}
            catch(const std::invalid_argument&){r.status="rejected-update";}
            o->mailbox->updates.clear();
        }else if(a.op=="send"||a.op=="capture") {
            auto lease=capture(o,a.path);const auto* row=cell(o,lease.identity);
            if(a.op=="send")r.status=dispatch(row?&lease:nullptr,a);
            else if(!row)r.status="rejected-stale";
            else if(!flag(*row,"visible"))r.status="rejected-hidden";
            else{saved.insert_or_assign(a.lease,std::move(lease));r.status="saved";}
        }else if(a.op=="move_owner") {
            if(slot(a.to).status=="active")r.status="rejected-owner";
            else{o->session.act("move_nested",a.to);slot(a.owner)={a.owner,"moved-from",o->token};slot(a.to)={a.to,"active",o->token};}
        }else if(a.op=="destroy") {
            o->session.act("clear_nested");r.journal=journal(o->session.environment());auto& entry=owners.at(static_cast<std::size_t>(o->token-1));
            entry.retired=o->snapshot();entry.retired.alive=false;slot(a.owner)={a.owner,"destroyed",o->token};entry.active.reset();o.reset();require(entry.witness.expired());
        }else require(false);
        return r;
    }
};
} // namespace graphics_ui::declarative_dsl::nested
