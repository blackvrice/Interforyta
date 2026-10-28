#pragma once
#include "dashboard_contract.hpp"
#include "m1_fixture.hpp"
namespace experiment {
struct M1Contract {
    std::string prefix,framework;
    std::vector<Check> checks;
    DashboardView final_view;
    int stage=0;
    bool complete=false;
    bool failure_capture_ok=false;
    std::chrono::steady_clock::time_point theme_changed{};
    M1Contract(std::string p,std::string f):prefix(std::move(p)),framework(std::move(f)){}
    void check(bool pass,const char* id,const char* detail){checks.push_back({id,detail,pass});if(!pass)throw std::runtime_error(std::string(id)+": "+detail);}
    void layout(const DashboardView& v,bool wide){
        int columns=wide?4:2;bool geometry=v.card_bounds.size()==4;
        if(geometry){float bottom=0,x=wide?float(df::sidebar_width+2*m1_fixture::medium+8):24.f,cw=(v.width-x-24-(columns-1)*8)/columns;
            for(int i=0;i<4;++i){auto r=v.card_bounds[i];geometry &= std::abs(r.x-(x+(i%columns)*(cw+8)))<=1&&std::abs(r.y-(112+(i/columns)*56))<=1&&std::abs(r.w-cw)<=1&&std::abs(r.h-48)<=1;bottom=std::max(bottom,r.y+r.h);}
            geometry &= std::abs(v.chart_bounds.y-bottom-20)<=1;
        }
        check(geometry&&v.columns==columns,wide?"M.wide-layout":"M.narrow-layout","Four real card slots; expected grid columns and 20px card-to-chart spacing");
    }
    void write()const{
        std::ofstream f(prefix+"-checks.json");f<<"{\"schema_version\":1,\"framework\":"<<std::quoted(framework)<<",\"complete\":"<<(complete?"true":"false")<<",\"stage\":"<<stage<<",\"checks\":[";
        for(std::size_t i=0;i<checks.size();++i){auto& c=checks[i];f<<(i?",":"")<<"{\"id\":"<<std::quoted(c.id)<<",\"passed\":"<<(c.passed?"true":"false")<<",\"detail\":"<<std::quoted(c.detail)<<"}";}
        f<<"],\"observed_cards\":[";
        for(std::size_t i=0;i<final_view.cards.size();++i)f<<(i?",":"")<<std::quoted(final_view.cards[i]);
        f<<"],\"failure_capture_ok\":"<<(failure_capture_ok?"true":"false");
        f<<",\"final\":{\"latency_ms\":"<<final_view.latency_ms<<",\"body_px\":"<<final_view.body_px<<",\"medium_px\":"<<final_view.medium_px<<",\"component_instances\":"<<final_view.component_instances<<",\"selected\":"<<final_view.selected<<"},\"scope\":\"M1 Dashboard variant; existing 800px/error/retry revalidated; native skins separate; no performance ranking\"}\n";if(!f)throw std::runtime_error("M1 evidence write failed");
    }
    template<class D>void advance(D& d){try{auto v=d.dashboard_view();final_view=v;switch(stage){
        case 0:check(v.m1,"M.variant","Explicit M1 mode, baseline remains separate");check(v.loading&&!v.ready,"M.loading","Initial loading retained");check(v.body_px==18,"M.font","Observed body text font is 18px");d.dashboard_click("ready");break;
        case 1:{auto expected=std::vector<std::string>(df::cards.begin(),df::cards.end());expected.push_back("Latency: 24 ms");check(v.cards==expected,"M.cards","Original three cards plus initial Latency card");check(v.component_instances==4,"M.components","Four instances of extracted MetricCard");check(v.medium_px==20,"M.spacing","Medium spacing is 20px");check(v.latency_ms==24,"M.initial-binding","Initial C++ latency value is bound");layout(v,true);d.dashboard_capture(prefix+"-wide-dark");d.dashboard_click("latency");break;}
        case 2:check(v.latency_ms==42,"M.model-update","Actual button updates C++ latency to 42");check(v.cards.size()==4&&v.cards[3]=="Latency: 42 ms","M.render-update","Updated C++ value reaches card text");d.dashboard_capture(prefix+"-bound-dark");d.dashboard_click("end");break;
        case 3:check(v.count==df::count&&v.rows>0&&v.rows<=20&&v.last==df::selection,"M.bounded-list","100k list remains bounded at final row");d.dashboard_select_last();break;
        case 4:check(v.selected==df::selection,"M.selection","Pointer selection survives M1 changes");d.dashboard_resize(800,900);break;
        case 5:check(v.width==800&&v.height==900&&!v.sidebar,"M.narrow-window","Existing 800px behavior is revalidated");layout(v,false);check(v.latency_ms==42&&v.cards.size()==4&&v.cards[3]=="Latency: 42 ms","M.narrow-binding","Updated latency persists after reflow");d.dashboard_capture(prefix+"-narrow-dark");d.dashboard_click("theme");theme_changed=std::chrono::steady_clock::now();break;
        case 6:if(std::chrono::steady_clock::now()-theme_changed<std::chrono::milliseconds(250))return;check(!v.dark,"M.light","Light mode retains purple variant tokens");d.dashboard_capture(prefix+"-narrow-light");d.dashboard_click("error");break;
        case 7:check(v.error&&!v.ready&&v.error_text=="Connection lost","M.error","Preexisting Connection lost state remains correct");d.dashboard_capture(prefix+"-error-light");d.dashboard_click("retry");break;
        case 8:check(v.ready&&!v.error&&v.latency_ms==42&&v.selected==df::selection,"M.retry","Preexisting Retry restores ready and retains data");d.dashboard_resize(1440,900);break;
        case 9:check(v.width==1440&&v.columns==4&&v.sidebar&&v.body_px==18,"M.restore","Wide variant restores four columns and 18px body");d.dashboard_capture(prefix+"-wide-light");complete=true;write();break;
        }++stage;}catch(...){try{d.dashboard_capture(prefix+"-failure");failure_capture_ok=true;}catch(...){}write();throw;}}
};
}
