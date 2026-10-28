#pragma once
#include "../common/dashboard_contract.hpp"

// Reusable native RmlUi MetricCard: construction, binding and actual element geometry.
struct MetricCard {
    static std::string markup(int index,const std::string& label) {
        return "<div class='placed card' data-component='MetricCard' id='card"+std::to_string(index)+"'>"+label+"</div>";
    }
    static void bind(Rml::Element* element,const std::string& label) {
        if(element->GetInnerRML()!=label)element->SetInnerRML(label);
    }
    static experiment::style::Rect bounds(Rml::Element* element) {
        auto p=element->GetAbsoluteOffset(Rml::BoxArea::Border),s=element->GetBox().GetSize(Rml::BoxArea::Border);
        return {p.x,p.y,s.x,s.y};
    }
};
