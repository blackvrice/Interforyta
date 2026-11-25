// Generated from validated GXML/GCSS by gxmlc --compile-core.
#pragma once
#include <graphics-ui/core/document.hpp>

namespace graphics_ui::generated {
inline core::Document document_settings() {
    using namespace core;
    return {
        {
            {"settings", {}, DocumentKind::window, {}, {}, false, 1, {280, {}, {}, {}, {}, {}, {}, {}}, "", "", "", "", true},
            {"main", 0, DocumentKind::panel, {}, {}, false, 1, {{}, {}, {}, {}, {}, {}, {}, {}}, "", "", "", "", true},
            {"summary", 1, DocumentKind::stack_panel, {"featured"}, {"caption-card", "card-template"}, false, 1, {{}, {}, {}, {}, {}, {}, {}, {}}, "", "", "", "", true},
            {"summary/status", 2, DocumentKind::text_block, {}, {}, false, 1, {{}, {}, {}, {}, {}, {}, {}, {}}, "", "status", "", "", true},
            {"mirror", 1, DocumentKind::stack_panel, {}, {"card-template"}, false, 1, {{}, {}, {}, {}, {}, {}, {}, {}}, "", "", "", "", true},
            {"mirror/status", 4, DocumentKind::text_block, {}, {}, false, 1, {{}, {}, {}, {}, {}, {}, {}, {}}, "", "status", "", "", true},
            {"form", 1, DocumentKind::grid, {}, {}, false, 1, {{}, {}, {}, {}, {}, {}, {}, {}}, "", "", "", "", true},
            {"username", 6, DocumentKind::text_box, {"field"}, {}, false, 1, {{}, {}, {}, {}, {}, {}, {}, {}}, "", "username", "", "set_username", true},
            {"actions", 6, DocumentKind::flex_panel, {}, {}, true, 1, {{}, {}, {}, {}, {}, {}, {}, {}}, "", "", "", "", true},
            {"save", 8, DocumentKind::button, {}, {}, false, 1, {{}, {}, {}, {}, {}, {}, {}, {}}, "Save", "", "valid", "save", true},
        },
        {
            {{{{}, "", {}, DocumentState::none, true, DocumentRelation::none}}, {{}, {}, {}, 14, {}, RenderColor{205, 216, 239}, RenderColor{24, 32, 48}, 2ull}},
            {{{DocumentKind::panel, "main", {}, DocumentState::none, false, DocumentRelation::none}}, {{}, {}, 4, {}, LayoutInsets{12, 8, 12, 8}, {}, {}, {}}},
            {{{DocumentKind::stack_panel, "", {}, DocumentState::none, false, DocumentRelation::none}}, {{}, {}, 2, {}, {}, {}, {}, {}}},
            {{{{}, "", {"featured"}, DocumentState::none, false, DocumentRelation::none}, {DocumentKind::text_block, "", {}, DocumentState::none, false, DocumentRelation::descendant}}, {{}, {}, {}, {}, {}, RenderColor{85, 204, 255}, {}, {}}},
            {{{{}, "caption-card", {}, DocumentState::none, false, DocumentRelation::none}, {DocumentKind::text_block, "", {}, DocumentState::none, false, DocumentRelation::child}}, {{}, {}, {}, {}, {}, RenderColor{249, 192, 122}, {}, {}}},
            {{{{}, "username", {}, DocumentState::none, false, DocumentRelation::none}}, {208, {}, {}, {}, {}, {}, {}, {}}},
            {{{{}, "", {"field"}, DocumentState::none, false, DocumentRelation::none}}, {200, {}, {}, 15, {}, {}, {}, {}}},
            {{{DocumentKind::grid, "", {}, DocumentState::none, false, DocumentRelation::none}, {DocumentKind::text_box, "", {"field"}, DocumentState::none, false, DocumentRelation::child}}, {{}, 28, {}, {}, {}, {}, RenderColor{38, 56, 77}, {}}},
            {{{DocumentKind::grid, "", {}, DocumentState::none, false, DocumentRelation::none}, {DocumentKind::text_box, "", {"field"}, DocumentState::focus, false, DocumentRelation::child}}, {{}, {}, {}, {}, {}, {}, RenderColor{65, 88, 115}, {}}},
            {{{DocumentKind::button, "", {}, DocumentState::none, false, DocumentRelation::none}}, {100, 28, {}, {}, {}, {}, RenderColor{48, 72, 128}, {}}},
            {{{DocumentKind::button, "", {}, DocumentState::hover, false, DocumentRelation::none}}, {{}, {}, {}, {}, {}, {}, RenderColor{73, 107, 177}, {}}},
            {{{DocumentKind::button, "", {}, DocumentState::pressed, false, DocumentRelation::none}}, {{}, {}, {}, {}, {}, {}, RenderColor{40, 69, 103}, {}}},
            {{{DocumentKind::button, "", {}, DocumentState::disabled, false, DocumentRelation::none}}, {{}, {}, {}, {}, {}, RenderColor{172, 180, 200}, RenderColor{66, 70, 81}, {}}},
        }
    };
}
}
