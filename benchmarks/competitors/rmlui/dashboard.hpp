#pragma once
#include "../common/dashboard_contract.hpp"
#include "../common/m1_contract.hpp"
#include "../common/runtime_startup.hpp"
#include "../common/runtime_list.hpp"
#include "../common/runtime_idle.hpp"
#include "metric_card.hpp"
#include <RmlUi/Core/ComputedValues.h>
#include <sstream>

struct RmlDashboard : Rml::EventListener {
    Rml::Context* context=nullptr;
    Rml::ElementDocument* document=nullptr;
    experiment::DashboardData state;
    int range_begin=-1,range_end=-1,updated=-2,version=-1;
    bool m1=false;
    int latency=24;
    HWND window=nullptr;
    Rml::Element* element(const std::string& id) const {
        auto* e=document->GetElementById(id); if(!e) throw std::runtime_error("Missing RmlUi Dashboard element: "+id); return e;
    }
    static std::string rgb(std::uint32_t c) { std::ostringstream s; s<<'#'<<std::hex<<std::setw(6)<<std::setfill('0')<<(c&0xffffff); return s.str(); }
    static std::string markup(bool m1=false) {
        using namespace experiment;
        std::ostringstream s;
        s<<"<rml><head><title>Dashboard</title><style>body{width:100%;height:100%;margin:0;font-family:Malgun Gothic;font-size:"<<(m1?18:16)<<"px;}"
         <<".placed{position:absolute;box-sizing:border-box;} input{height:32px;padding:6px;border-width:1px;tab-index:auto;}"
         <<"#title{top:24px;font-size:28px;} #sidebar{left:16px;top:112px;width:220px;height:700px;padding:16px;}"
         <<"#ready{position:absolute;left:0;top:0;width:100%;height:100%;} .card{top:112px;height:48px;padding:12px;}"
         <<"#list{height:"<<df::viewport_height<<"px;overflow-y:auto;overflow-x:hidden;} #spacer{display:block;position:relative;width:100%;height:"<<df::count*df::row_height<<"px;}"
         <<"#rows{position:absolute;left:0;top:0;width:100%;height:100%;} .data-row{position:absolute;left:0;width:100%;height:"<<df::row_height<<"px;padding-left:12px;padding-top:10px;box-sizing:border-box;}";
        for(bool light:{false,true}) { auto p=light?style::light_palette:style::dark_palette; std::string selector=light?"body.light":"body";
            if(m1)p.accent=0xffa778ed;
            s<<selector<<"{background-color:"<<rgb(p.background)<<";color:"<<rgb(p.text)<<";}"
             <<selector<<" #sidebar,"<<selector<<" .card,"<<selector<<" #list,"<<selector<<" input{background-color:"<<rgb(p.surface)<<";color:"<<rgb(p.text)<<";}"
             <<selector<<" input{border-color:"<<rgb(p.accent)<<";}"<<selector<<" .point,"<<selector<<" .selected{background-color:"<<rgb(p.accent)<<";}"<<selector<<" #error-label{color:"<<rgb(p.error)<<";}";
        }
        s<<"</style></head><body><div id='title' class='placed'>Dashboard</div><div id='sidebar' class='placed'>Overview</div>";
        s<<"<div id='loading-label' class='placed'>Loading...</div><div id='error-label' class='placed'>"<<df::error<<"</div><div id='ready'>";
        for(int i=0;i<(m1?4:3);++i)s<<MetricCard::markup(i,i<3?std::string(df::cards[i]):"Latency: 24 ms");
        for(int i=0;i<8;++i) s<<"<div class='placed point' id='point"<<i<<"' sample='"<<df::chart[i]<<"'/>";
        s<<"<div class='placed' id='list'><div id='spacer'><div id='rows'/></div></div><div class='placed' id='selection'/></div>";
        for(auto action:{"theme","loading","ready","error","retry","top","end","update"}) s<<"<input class='placed' type='button' id='action-"<<action<<"'>"<<(std::string(action)=="theme"?"Toggle theme":std::string(action)=="update"?"Update selected":action)<<"</input>";
        if(m1)s<<"<input class='placed' type='button' id='action-latency'>Update latency</input>";
        s<<"</body></rml>";
        return s.str();
    }
    void ProcessEvent(Rml::Event& event) override {
        auto* target=event.GetCurrentElement(); auto id=target->GetId();
        if(id.starts_with("row-")) { state.selected=target->GetAttribute<int>("row-id",-1); return; }
        auto action=id.substr(7);
        if(action=="top") element("list")->SetScrollTop(0);
        else if(action=="end") element("list")->SetScrollTop(float(state.logical_count*experiment::df::row_height));
        else if(action=="update") state.update();
        else if(action=="latency")latency=42;
        else if(action=="theme") state.dark=!state.dark;
        else state.state=action=="retry"?"ready":action;
    }
    void place(const std::string& id,float x,float y,float w,float h) {
        auto* e=element(id); for(auto [key,value]:{std::pair{"left",x},{"top",y},{"width",w},{"height",h}}) e->SetProperty(key,std::to_string(value)+"px");
    }
    void sync() {
        using namespace experiment;
        auto size=context->GetDimensions();bool wide=size.x>=df::breakpoint;
        float width=float(size.x),x=m1?(wide?268.f:24.f):dashboard_x(width),w=width-x-24;
        float chart_y=m1?(wide?180.f:236.f):dashboard_chart_y(width),list_y=chart_y+136;
        document->SetClass("light",!state.dark);
        place("title",x,24,400,36); element("sidebar")->SetProperty("display",wide?"block":"none");
        place("action-theme",width-170,24,146,32);
        for(int i=0;i<3;++i) place(std::string("action-")+(i==0?"loading":i==1?"ready":"error"),x+i*108,64,100,32);
        place("loading-label",x,112,w,32); place("error-label",x,112,w,32); place("action-retry",x,160,120,32);
        element("ready")->SetProperty("display",state.state=="ready"?"block":"none");
        element("loading-label")->SetProperty("display",state.state=="loading"?"block":"none");
        element("error-label")->SetProperty("display",state.state=="error"?"block":"none");
        element("action-retry")->SetProperty("display",state.state=="error"?"block":"none");
        int columns=wide?(m1?4:3):(m1?2:1);
        for(int i=0;i<(m1?4:3);++i) {float cw=(w-(columns-1)*8)/columns;place("card"+std::to_string(i),x+(i%columns)*(cw+8),112.f+(i/columns)*56,cw,48);}
        if(m1)MetricCard::bind(element("card3"),"Latency: "+std::to_string(latency)+" ms");
        for(int i=0;i<8;++i) place("point"+std::to_string(i),x+i*w/8,chart_y+80-df::chart[i]*1.5f,w/8-8,df::chart[i]*1.5f);
        for(int i=0;i<3;++i) { auto id=std::string("action-")+(i==0?"top":i==1?"end":"update"); place(id,x+i*88,chart_y+96,i==2?160.f:80.f,32); element(id)->SetProperty("display",state.state=="ready"?"block":"none"); }
        if(m1){place("action-latency",x+344,chart_y+96,160,32);element("action-latency")->SetProperty("display",state.state=="ready"?"block":"none");}
        place("list",x,list_y,w,float(df::viewport_height)); place("selection",x,list_y+416,w,24); element("selection")->SetInnerRML("Selected: "+std::to_string(state.selected));
        // Give the virtual canvas a definite containing size for percentage-width rows.
        place("spacer",0,0,w-16,float(state.logical_count*df::row_height));
        place("rows",0,0,w-16,float(state.logical_count*df::row_height));
        auto range=graphics_ui::research::visible_range(state.logical_count,element("list")->GetScrollTop(),df::viewport_height,df::row_height,df::overscan);
        if(range_begin!=int(range.begin)||range_end!=int(range.end)||updated!=state.updated_index||version!=state.update_version) {
            range_begin=int(range.begin); range_end=int(range.end); updated=state.updated_index;version=state.update_version;
            std::ostringstream rows;
            for(int i=range_begin;i<range_end;++i) rows<<"<div class='data-row' id='row-"<<i<<"' row-id='"<<i<<"' style='top:"<<i*df::row_height<<"px;'>"<<state.label(i)<<"</div>";
            element("rows")->SetInnerRML(rows.str());
            for(int i=range_begin;i<range_end;++i) element("row-"+std::to_string(i))->AddEventListener("click",this);
        }
        for(int i=range_begin;i<range_end;++i) element("row-"+std::to_string(i))->SetClass("selected",i==state.selected);
    }
    experiment::DashboardView dashboard_view() const {
        using namespace experiment;
        DashboardView v; auto size=context->GetDimensions(); v.width=size.x; v.height=size.y; v.count=int(std::lround(element("list")->GetScrollHeight()/df::row_height));
        v.list_rect=MetricCard::bounds(element("list"));v.scroll_y=element("list")->GetScrollTop();v.update_version=state.update_version;
        v.sidebar=element("sidebar")->IsVisible(); v.columns=v.width>=df::breakpoint?(m1?4:3):(m1?2:1); v.ready=element("ready")->IsVisible(); v.loading=element("loading-label")->IsVisible(); v.error=element("error-label")->IsVisible(); v.selected=state.selected; v.dark=!document->IsClassSet("light");
        v.m1=m1;v.body_px=int(element("loading-label")->GetComputedValues().font_size());v.latency_ms=latency;v.error_text=element("error-label")->GetInnerRML();
        if(v.ready) {
            float bottom=0;
            for(int i=0;i<(m1?4:3);++i){auto* e=element("card"+std::to_string(i));v.cards.push_back(e->GetInnerRML());v.card_bounds.push_back(MetricCard::bounds(e));auto r=v.card_bounds.back();bottom=std::max(bottom,r.y+r.h);if(e->GetAttribute<Rml::String>("data-component","")=="MetricCard")++v.component_instances;}
            auto first=MetricCard::bounds(element("point0"));v.chart_bounds={first.x,first.y+first.h-80,float(v.width)-first.x-24,80};v.medium_px=int(std::lround(v.chart_bounds.y-bottom));
            for(int i=0;i<8;++i) v.chart.push_back(element("point"+std::to_string(i))->GetAttribute<int>("sample",-1));
            auto* rows=element("rows"); v.rows=rows->GetNumChildren();
            for(int i=0;i<v.rows;++i) { auto* row=rows->GetChild(i); int id=row->GetAttribute<int>("row-id",-1); v.first=v.first<0?id:std::min(v.first,id); if(id>v.last) { v.last=id; v.last_label=row->GetInnerRML(); auto p=row->GetAbsoluteOffset(Rml::BoxArea::Border),s=row->GetBox().GetSize(Rml::BoxArea::Border); v.last_rect={p.x,p.y,s.x,s.y}; } }
        }
        return v;
    }
    void pointer(float x,float y) { context->ProcessMouseMove(int(std::lround(x)),int(std::lround(y)),0); context->ProcessMouseButtonDown(0,0); context->ProcessMouseButtonUp(0,0); }
    void dashboard_click(const std::string& action) { auto* e=element("action-"+action); auto p=e->GetAbsoluteOffset(),s=e->GetBox().GetSize(); pointer(p.x+s.x/2,p.y+s.y/2); }
    void dashboard_select_last() { auto r=dashboard_view().last_rect; pointer(r.x+50,r.y+r.h/2); }
    void dashboard_select_first(){auto r=dashboard_view().list_rect;pointer(r.x+50,r.y+20);}
    void dashboard_resize(int w,int h) { experiment::resize_owned_window(window,w,h); }
    void dashboard_capture(const std::string& path) { auto s=context->GetDimensions(); experiment::save_gl(path+".ppm",s.x,s.y); }
};
inline int run_dashboard(int argc,char** argv,experiment::RuntimeClock::time_point runtime_entry=experiment::RuntimeClock::now()) {
    const experiment::RuntimeIdleOptions idle_options(argc,argv);
    const bool runtime_idle=idle_options.enabled;
    std::shared_ptr<experiment::RuntimeIdleCounters> idle_counters;
    if(runtime_idle)idle_counters=std::make_shared<experiment::RuntimeIdleCounters>(idle_options,argv[2],"rmlui");
    const experiment::RuntimeListOptions list_options(argc,argv);
    const bool runtime_list=list_options.enabled;
    const bool runtime_startup=argc>=3&&std::string_view(argv[1])=="--runtime-startup";
    bool verify=argc>=3 && std::string_view(argv[1])=="--verify-dashboard";
    bool verify_m1=argc>=3 && std::string_view(argv[1])=="--verify-m1";
    bool m1_mode=runtime_idle || runtime_list || runtime_startup || verify_m1 || (argc>=2 && std::string_view(argv[1])=="--m1-dashboard");
    if(!Backend::Initialize("GraphicsUI RmlUi Dashboard",experiment::df::width,experiment::df::height,true)) throw std::runtime_error("Dashboard backend failed");
    Rml::SetSystemInterface(Backend::GetSystemInterface()); Rml::SetRenderInterface(Backend::GetRenderInterface());
    if(!Rml::Initialise() || !Rml::LoadFontFace(experiment::style::font_file)) throw std::runtime_error("Dashboard initialization failed");
    RmlDashboard host; host.context=Rml::CreateContext("dashboard",{experiment::df::width,experiment::df::height});
    host.m1=m1_mode;host.state.logical_count=list_options.count;host.state.versioned_updates=runtime_list;
    if(!host.context) throw std::runtime_error("Dashboard context failed");
    EnumThreadWindows(GetCurrentThreadId(),[](HWND w,LPARAM p)->BOOL { wchar_t title[128]{}; GetWindowTextW(w,title,128); if(std::wstring_view(title)==L"GraphicsUI RmlUi Dashboard") *reinterpret_cast<HWND*>(p)=w; return TRUE; },reinterpret_cast<LPARAM>(&host.window));
    if(!host.window) throw std::runtime_error("Owned Dashboard window missing");
    host.document=host.context->LoadDocumentFromMemory(RmlDashboard::markup(m1_mode)); if(!host.document) throw std::runtime_error("Dashboard document failed");
    for(auto action:{"theme","loading","ready","error","retry","top","end","update"}) host.element(std::string("action-")+action)->AddEventListener("click",&host);
    if(m1_mode)host.element("action-latency")->AddEventListener("click",&host);
    host.document->Show(); host.sync();
    std::unique_ptr<experiment::RuntimeList> list_probe;
    if(runtime_list)list_probe=std::make_unique<experiment::RuntimeList>(argv[2],"rmlui",list_options);
    std::unique_ptr<experiment::RuntimeStartup> runtime_probe;
    if(runtime_startup||runtime_idle)runtime_probe=std::make_unique<experiment::RuntimeStartup>(runtime_entry,argv[2],"rmlui");
    std::unique_ptr<experiment::DashboardContract> contract;
    std::unique_ptr<experiment::M1Contract> m1_contract;
    if(verify_m1)m1_contract=std::make_unique<experiment::M1Contract>(argv[2],"rmlui");
    if(verify) contract=std::make_unique<experiment::DashboardContract>(argv[2],"rmlui","custom bounded DOM window with native overflow scrolling; actual row elements");
    for(int frame=0;Backend::ProcessEvents(host.context);++frame) {
        // The pinned sample backend only forwards WM_SIZE while ProcessEvents is active.
        // Synchronous owned-window resize must also reach the UI context.
        RECT client{}; GetClientRect(host.window,&client);
        Rml::Vector2i size{client.right-client.left,client.bottom-client.top};
        if(host.context->GetDimensions()!=size) host.context->SetDimensions(size);
        host.context->Update(); host.sync(); host.context->Update(); Backend::BeginFrame(); host.context->Render();
        if(runtime_idle)idle_counters->render();
        if(runtime_list){list_probe->advance(host);if(list_probe->complete)break;}
        if((runtime_startup||runtime_idle)&&!runtime_probe->complete){runtime_probe->advance(host);if(runtime_probe->complete){if(runtime_idle)idle_counters->ready();else break;}}
        if(verify && frame>=12 && frame%4==0) { contract->advance(host); if(contract->complete) break; }
        if(verify_m1 && frame>=12 && frame%4==0) {m1_contract->advance(host);if(m1_contract->complete)break;}
        Backend::PresentFrame();
    }
    bool passed=(!runtime_idle||(runtime_probe&&runtime_probe->complete))&&(!runtime_list||list_probe->complete)&&(!runtime_startup||runtime_probe->complete)&&(!verify||contract->complete)&&(!verify_m1||m1_contract->complete);
    if(runtime_idle)idle_counters->finish(passed);
    Rml::Shutdown(); Backend::Shutdown(); return passed?0:1;
}
