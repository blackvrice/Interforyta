#pragma once
#include "runtime_startup.hpp"

namespace experiment {
struct RuntimeListOptions {
    bool enabled=false,pilot=false;
    int count=df::count;
    RuntimeListOptions(int argc,char** argv){
        enabled=argc>=2&&std::string_view(argv[1])=="--runtime-list";
        if(!enabled)return;
        if((argc!=4&&argc!=5)||(std::string_view(argv[3])!="10000"&&std::string_view(argv[3])!="100000"))throw std::runtime_error("R2 requires prefix and count 10000/100000");
        count=std::stoi(argv[3]);pilot=argc==5;
        if(pilot&&std::string_view(argv[4])!="--pilot")throw std::runtime_error("Unexpected R2 option");
    }
};
struct RuntimeListSample {
    int cycle,operation,ticks,rows,first,last,selected,version;
    double dispatch_ms,observed_ms;
    float scroll_y;
    float last_y,last_h,list_y,list_h;
    std::string last_label;
};
struct RuntimeList {
    static constexpr const char* operations[]={"scroll_end","select_last","update_selected","scroll_top","select_top"};
    std::string prefix,framework;
    RuntimeListOptions options;
    int warmup,total,stage=0,cycle=0,operation=0,ticks=0,request_tick=0;
    int setup_retries=0;
    bool complete=false;
    double dispatch_ms=0;
    RuntimeClock::time_point entry=RuntimeClock::now(),requested=entry;
    std::vector<RuntimeListSample> samples;
    DashboardView last_view;
    RuntimeList(std::string path,std::string name,RuntimeListOptions config):prefix(std::move(path)),framework(std::move(name)),options(config),warmup(config.pilot?2:30),total(warmup+(config.pilot?3:300)){
        for(auto suffix:{"-list.json","-top.png","-top.ppm","-end.png","-end.ppm"})if(std::filesystem::exists(prefix+suffix))throw std::runtime_error("R2 output already exists");
        samples.reserve(total*5);
    }
    std::string updated(int version)const{return "Updated Item "+std::to_string(options.count-1)+" #"+std::to_string(version);}
    bool ready(const DashboardView& v)const{return v.ready&&v.m1&&v.dark&&v.width==1440&&v.height==900&&v.count==options.count&&v.rows>0&&v.rows<=20&&v.columns==4&&v.body_px==18&&v.medium_px==20&&std::abs(v.list_rect.h-400)<=2;}
    bool top(const DashboardView& v)const{return v.first==0&&std::abs(v.scroll_y)<=2;}
    bool end(const DashboardView& v)const{
        auto r=v.last_rect,l=v.list_rect;
        return v.last==options.count-1&&std::abs(v.scroll_y-(options.count*40-400))<=2
            &&r.h>=38&&r.h<=42&&r.y>=l.y-2&&r.y+r.h<=l.y+l.h+2;
    }
    template<class D>void issue(D& d){
        request_tick=ticks;requested=RuntimeClock::now();
        if(operation==0)d.dashboard_click("end");else if(operation==1)d.dashboard_select_last();
        else if(operation==2)d.dashboard_click("update");else if(operation==3)d.dashboard_click("top");else d.dashboard_select_first();
        dispatch_ms=std::chrono::duration<double,std::milli>(RuntimeClock::now()-requested).count();
    }
    void write(bool passed)const{
        std::ofstream f(prefix+"-list.json");
        f<<"{\"schema_version\":1,\"case_id\":\"r2-list-request-observed-v1\",\"framework\":"<<std::quoted(framework)
         <<",\"complete\":"<<(passed?"true":"false")<<",\"count\":"<<options.count<<",\"pilot\":"<<(options.pilot?"true":"false")
         <<",\"warmup_cycles\":"<<warmup<<",\"sample_cycles\":"<<total-warmup<<",\"final_version\":"<<cycle
         <<",\"setup_retries\":"<<setup_retries
         <<",\"width\":1440,\"height\":900,\"body_px\":18,\"columns\":4,\"medium_px\":20,\"viewport_height\":400,\"row_height\":40"
         <<",\"diagnostic\":{\"stage\":"<<stage<<",\"selected\":"<<last_view.selected<<",\"first\":"<<last_view.first<<",\"last\":"<<last_view.last<<",\"scroll_y\":"<<last_view.scroll_y
         <<",\"ready\":"<<(last_view.ready?"true":"false")<<",\"loading\":"<<(last_view.loading?"true":"false")<<",\"observed_count\":"<<last_view.count<<",\"observed_rows\":"<<last_view.rows
         <<",\"list_y\":"<<last_view.list_rect.y<<",\"list_h\":"<<last_view.list_rect.h<<",\"last_y\":"<<last_view.last_rect.y<<",\"last_h\":"<<last_view.last_rect.h<<"}"
         <<",\"samples\":["<<std::setprecision(12);
        for(std::size_t i=0;i<samples.size();++i){auto s=samples[i];f<<(i?",":"")<<"{\"cycle\":"<<s.cycle<<",\"operation\":"<<std::quoted(operations[s.operation])
            <<",\"warmup\":"<<(s.cycle<warmup?"true":"false")<<",\"dispatch_ms\":"<<s.dispatch_ms<<",\"observed_ms\":"<<s.observed_ms
            <<",\"ticks\":"<<s.ticks<<",\"rows\":"<<s.rows<<",\"first\":"<<s.first<<",\"last\":"<<s.last
            <<",\"selected\":"<<s.selected<<",\"version\":"<<s.version<<",\"scroll_y\":"<<s.scroll_y
            <<",\"last_y\":"<<s.last_y<<",\"last_h\":"<<s.last_h<<",\"list_y\":"<<s.list_y<<",\"list_h\":"<<s.list_h
            <<",\"last_label\":"<<std::quoted(s.last_label)<<"}";}
        f<<"],\"gpu_ms\":null,\"cpu_frame_ms\":null,\"input_to_display_ms\":null}\n";
        if(!f)throw std::runtime_error("R2 write failed");
    }
    template<class D>void advance(D& d){try{
        ++ticks;
        if(stage<3&&RuntimeClock::now()-entry>std::chrono::seconds(15))throw std::runtime_error("R2 setup timeout");
        if(stage>=3&&RuntimeClock::now()-requested>std::chrono::seconds(5))throw std::runtime_error("R2 action timeout: stage="+std::to_string(stage)+", cycle="+std::to_string(cycle)+", operation="+operations[operation]);
        if(stage==0&&!runtime_visible_window())return;
        auto v=d.dashboard_view();last_view=v;
        if(stage==0){if(!v.loading||!v.m1)return;d.dashboard_click("ready");requested=RuntimeClock::now();stage=1;return;}
        // Only untimed setup requests retry while native window/delegate activation is pending.
        if(stage==1&&v.loading&&RuntimeClock::now()-requested>std::chrono::milliseconds(100)){d.dashboard_click("ready");requested=RuntimeClock::now();++setup_retries;return;}
        if(!ready(v))return;
        if(stage==1){if(!top(v)||v.update_version!=0)return;d.dashboard_select_first();requested=RuntimeClock::now();stage=2;return;}
        if(stage==2){
            if(!top(v))return;
            if(v.selected!=0){if(RuntimeClock::now()-requested>std::chrono::milliseconds(100)){d.dashboard_select_first();requested=RuntimeClock::now();++setup_retries;}return;}
            stage=3;issue(d);return;
        }
        if(stage==3){
            bool matched=false;
            if(operation<2)matched=end(v)&&v.update_version==cycle&&v.last_label==(cycle?updated(cycle):"Item "+std::to_string(options.count-1))&&(operation==0?v.selected==0:v.selected==options.count-1);
            else if(operation==2)matched=end(v)&&v.selected==options.count-1&&v.update_version==cycle+1&&v.last_label==updated(cycle+1);
            else matched=top(v)&&v.update_version==cycle+1&&v.selected==(operation==3?options.count-1:0);
            if(!matched)return;
            double elapsed=std::chrono::duration<double,std::milli>(RuntimeClock::now()-requested).count();
            samples.push_back({cycle,operation,ticks-request_tick,v.rows,v.first,v.last,v.selected,v.update_version,dispatch_ms,elapsed,v.scroll_y,v.last_rect.y,v.last_rect.h,v.list_rect.y,v.list_rect.h,v.last_label});
            if(++operation==5){operation=0;++cycle;}
            if(cycle<total){issue(d);return;}
            // Both readbacks and final end/selection proof are outside the timing samples.
            d.dashboard_capture(prefix+"-top");requested=RuntimeClock::now();d.dashboard_click("end");stage=4;return;
        }
        if(stage==4){if(!end(v)||v.last_label!=updated(total)||v.update_version!=total)return;d.dashboard_select_last();requested=RuntimeClock::now();stage=5;return;}
        if(stage==5){if(!end(v)||v.selected!=options.count-1||v.last_label!=updated(total))return;d.dashboard_capture(prefix+"-end");write(true);complete=true;}
    }catch(...){try{d.dashboard_capture(prefix+"-failure");}catch(...){}if(!std::filesystem::exists(prefix+"-list.json"))write(false);throw;}}
};
}
