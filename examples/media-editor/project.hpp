#pragma once

#include "../docking/workspace.hpp"
#include "timeline.hpp"

namespace graphics_ui::example::media_editor {

inline constexpr DockPaneId library_pane = 1, preview_pane = 2, inspector_pane = 3,
    effects_pane = 4, audio_pane = 5, timeline_pane = 6;
inline constexpr std::array media_panes{library_pane, preview_pane, inspector_pane, effects_pane, audio_pane, timeline_pane};
inline constexpr std::array media_labels{L"Library", L"Preview", L"Inspector", L"Effects", L"Audio", L"Timeline"};

inline docking::Workspace makeWorkspace() {
    docking::Workspace work(media_panes, {1100, 720});
    work.dock(timeline_pane, preview_pane, DockSide::bottom);
    work.dock(library_pane, preview_pane, DockSide::left);
    work.dock(inspector_pane, preview_pane, DockSide::right);
    work.dock(effects_pane, inspector_pane, DockSide::tab_after);
    work.dock(audio_pane, effects_pane, DockSide::tab_after);
    work.resizeDivider(0, .53);
    work.resizeDivider(1, .23);
    work.resizeDivider(2, .58);
    work.select(inspector_pane);
    work.select(timeline_pane);
    return work;
}

inline Timeline makeProject(bool linked_video = false) {
    Timeline model({{L"Harbor", Kind::video, 510}, {L"Night traffic", Kind::video, 380},
                    {L"Narration", Kind::audio, 560, 72}, {L"Ambient bed", Kind::audio, 650, 48},
                    {L"Skyline", Kind::video, 440}},
                   {{L"V1", Kind::video}, {L"V2", Kind::video}, {L"A1", Kind::audio}, {L"A2", Kind::audio}});
    require(model.insert(1, 0, 12, 78, linked_video ? 0 : 20).has_value() && model.insert(2, 1, 150, 126).has_value() &&
            model.insert(3, 2, 0, 180).has_value() && model.insert(4, 3, 0, 230).has_value(), "Seed the Media Editor project");
    return model;
}

} // namespace graphics_ui::example::media_editor
