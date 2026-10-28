#pragma once
#include "../common/dashboard_contract.hpp"
#include "metric_card.hpp"
#include <map>

struct ImGuiDashboard {
    experiment::DashboardData state;
    experiment::DashboardView view;
    std::map<std::string,experiment::style::Rect> buttons;
    float requested_scroll=-1;
    bool m1=false;
    int latency=24;
    static ImVec4 color(std::uint32_t c) { return {float((c>>16)&255)/255,float((c>>8)&255)/255,float(c&255)/255,1}; }
    bool button(const char* id,const char* text,float x,float y,float w) {
        ImGui::SetCursorPos({x,y}); ImGui::PushID(id); bool clicked=ImGui::Button(text,{w,32});
        auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax(); buttons[id]={a.x,a.y,b.x-a.x,b.y-a.y}; ImGui::PopID(); return clicked;
    }
    void draw() {
        using namespace experiment;
        ImGui::PushFont(nullptr,m1?18.f:16.f);
        auto size=ImGui::GetIO().DisplaySize;
        float x=m1?(size.x>=900?268.f:24.f):dashboard_x(size.x),w=size.x-x-24;
        float chart_y=m1?(size.x>=900?180.f:236.f):dashboard_chart_y(size.x),list_y=chart_y+136;
        auto p=state.dark?style::dark_palette:style::light_palette;
        if(m1)p.accent=0xffa778ed;
        view={}; view.width=int(size.x); view.height=int(size.y); view.count=state.logical_count; view.dark=state.dark; view.sidebar=size.x>=df::breakpoint; view.columns=view.sidebar?(m1?4:3):(m1?2:1);
        view.update_version=state.update_version;
        view.m1=m1;view.body_px=int(ImGui::GetFontSize());view.medium_px=m1?20:16;view.latency_ms=latency;
        ImGui::SetCursorPos({x,24}); ImGui::PushFont(nullptr,28); ImGui::TextUnformatted("Dashboard"); ImGui::PopFont();
        if(button("theme",state.dark?"Light theme":"Dark theme",size.x-170,24,146)) state.dark=!state.dark;
        for(int i=0;i<3;++i) { const char* s=i==0?"loading":i==1?"ready":"error"; if(button(s,s,x+i*108,64,100)) state.state=s; }
        if(view.sidebar) { ImGui::GetWindowDrawList()->AddRectFilled({16,112},{236,812},ImGui::ColorConvertFloat4ToU32(color(p.surface))); ImGui::SetCursorPos({32,128}); ImGui::TextUnformatted("Overview"); }
        view.ready=state.state=="ready"; view.loading=state.state=="loading"; view.error=state.state=="error";
        if(!view.ready) {
            ImGui::SetCursorPos({x,112}); ImGui::TextUnformatted(view.loading?"Loading...":df::error);
            if(view.error && button("retry","Retry",x,160,120)) state.state="ready";
            view.error_text=view.error?df::error:"";
            view.selected=state.selected; ImGui::PopFont(); return;
        }
        for(int i=0;i<(m1?4:3);++i) {
            float cw=(w-(view.columns-1)*8)/view.columns,cx=x+(i%view.columns)*(cw+8),cy=112.f+(i/view.columns)*56;
            auto label=i<3?std::string(df::cards[i]):"Latency: "+std::to_string(latency)+" ms";
            ImGui::PushID(i);
            view.card_bounds.push_back(MetricCard::draw(label,cx,cy,cw,ImGui::ColorConvertFloat4ToU32(color(p.surface))));
            ImGui::PopID();++view.component_instances;view.cards.push_back(label);
        }
        view.chart_bounds={x,chart_y,w,80};
        for(int i=0;i<8;++i) { float bx=x+i*w/8,by=chart_y+80-df::chart[i]*1.5f; ImGui::GetWindowDrawList()->AddRectFilled({bx,by},{bx+w/8-8,chart_y+80},ImGui::ColorConvertFloat4ToU32(color(p.accent))); view.chart.push_back(df::chart[i]); }
        if(button("top","Top",x,chart_y+96,80)) requested_scroll=0;
        if(button("end","End",x+88,chart_y+96,80)) requested_scroll=float(state.logical_count*df::row_height);
        if(button("update","Update selected",x+176,chart_y+96,160)) state.update();
        if(m1 && button("latency","Update latency",x+344,chart_y+96,160))latency=42;
        ImGui::SetCursorPos({x,list_y});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{0,0});
        ImGui::PushStyleColor(ImGuiCol_ChildBg,color(p.surface));
        if(ImGui::BeginChild("DashboardVirtualList",{w,float(df::viewport_height)},ImGuiChildFlags_None)) {
            if(requested_scroll>=0) { ImGui::SetScrollY(requested_scroll); requested_scroll=-1; }
            view.scroll_y=ImGui::GetScrollY();
            ImGuiListClipper clipper; clipper.Begin(state.logical_count,float(df::row_height));
            while(clipper.Step()) for(int i=clipper.DisplayStart;i<clipper.DisplayEnd;++i) {
                ImGui::PushID(i); auto label=state.label(i);
                if(ImGui::Selectable(label.c_str(),state.selected==i,0,{0,float(df::row_height)})) state.selected=i;
                auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
                ++view.rows; view.first=view.first<0?i:std::min(view.first,i);
                if(i>view.last) { view.last=i; view.last_label=label; view.last_rect={a.x,a.y,b.x-a.x,b.y-a.y}; }
                ImGui::PopID();
            }
        } ImGui::EndChild();
        {auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();view.list_rect={a.x,a.y,b.x-a.x,b.y-a.y};}
        ImGui::PopStyleColor(); ImGui::PopStyleVar();
        view.selected=state.selected; ImGui::SetCursorPos({x,list_y+416}); ImGui::Text("Selected: %d",state.selected);
        view.update_version=state.update_version;
        ImGui::PopFont();
    }
};
