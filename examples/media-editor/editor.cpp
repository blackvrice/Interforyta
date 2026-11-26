#include "editor.hpp"

#ifdef GUI_MEDIA_VIDEO
#include "video_preview.hpp"
#endif

#include <utility>

namespace graphics_ui::example::media_editor {
namespace {
using docking::contains;
constexpr COLORREF panel = RGB(23, 29, 41), raised = RGB(34, 43, 59), edge = RGB(54, 66, 85),
    ink = RGB(229, 238, 250), muted = RGB(161, 179, 202), accent = RGB(103, 226, 222),
    video_color = RGB(53, 94, 150), audio_color = RGB(41, 108, 90), selection_color = RGB(37, 121, 128);
constexpr double row_height = 38;
constexpr std::array effect_labels{L"Original", L"Monochrome", L"Warm"};

struct Painter {
    HDC dc;
    UINT dpi;

    RECT rect(LayoutRect box) const {
        const auto convert = [this](double unit) { return static_cast<LONG>(std::lround(unit * dpi / 96.)); };
        return {convert(box.x), convert(box.y), convert(box.x + box.width), convert(box.y + box.height)};
    }
    void fill(LayoutRect box, COLORREF color) const {
        if (box.width <= 0 || box.height <= 0) return;
        const auto pixels = rect(box);
        SetDCBrushColor(dc, color);
        ::FillRect(dc, &pixels, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    void text(LayoutRect box, std::wstring_view value, COLORREF color = ink) const {
        if (box.width <= 1 || box.height <= 1) return;
        auto pixels = rect(box);
        SetTextColor(dc, color);
        DrawTextW(dc, value.data(), static_cast<int>(value.size()), &pixels,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    void button(LayoutRect box, std::wstring_view value, bool active = false) const {
        fill(box, active ? selection_color : raised);
        box.x += 7;
        box.width -= 12;
        text(box, value);
    }
};

LayoutRect line(LayoutRect area, double y, double height = 24) {
    return {area.x + 10, area.y + y, std::max(0., area.width - 20), height};
}

LayoutRect previewArea(LayoutRect area) { return line(area, 10, std::max(0., area.height - 47)); }

LayoutRect libraryRow(LayoutRect area, std::size_t index) { return line(area, 30 + static_cast<double>(index) * 29, 26); }
LayoutRect effectRow(LayoutRect area, std::size_t index) { return line(area, 41 + static_cast<double>(index) * 33, 29); }

std::array<LayoutRect, 4> audioButtons(LayoutRect row) {
    const double cell = std::max(0., (row.width - 9) / 4);
    return {{{row.x, row.y, cell, row.height}, {row.x + cell + 3, row.y, cell, row.height},
             {row.x + 2 * (cell + 3), row.y, cell, row.height}, {row.x + 3 * (cell + 3), row.y, cell, row.height}}};
}

LayoutRect gridArea(LayoutRect area) {
    return {area.x + 63, area.y + 39, std::max(0., area.width - 73), std::max(0., area.height - 67)};
}

std::wstring timeLabel(Frame frame) {
    return std::to_wstring(frame / frames_per_second) + L":" + (frame % frames_per_second < 10 ? L"0" : L"") +
        std::to_wstring(frame % frames_per_second);
}
} // namespace

std::optional<Clip> Editor::selectedClip() const {
    return selection.empty() ? std::nullopt : timeline.find(selection.back());
}

std::optional<Clip> Editor::clipAtPlayhead() const {
    for (std::size_t index = timeline.tracks().size(); index > 0; --index) {
        if (timeline.tracks()[index - 1].kind == Kind::video) {
            if (auto clip = timeline.at(index - 1, playhead)) return clip;
        }
    }
    return std::nullopt;
}

#ifdef GUI_MEDIA_VIDEO
DockPaneId Editor::nativePane() const noexcept { return video_preview ? preview_pane : 0; }

void Editor::refreshNativePane(HWND root, std::optional<docking::NativePane> pane) {
    const auto clip = pane ? clipAtPlayhead() : std::nullopt;
    const auto key = clip && clip->asset == 1 ? std::optional{VideoKey{clip->source + playhead - clip->start, clip->effect}} : std::nullopt;
    video_preview->refresh(root, pane, pane ? previewArea(pane->area) : LayoutRect{}, key);
}

void Editor::releaseNativePane(HWND surface) noexcept {
    if (video_preview) video_preview->release(surface);
}
#endif

Frame Editor::frameAt(LayoutRect grid, double x) const {
    const auto offset = std::clamp((x - grid.x) / pixels_per_frame, -static_cast<double>(project_limit),
                                   static_cast<double>(project_limit));
    return std::clamp(origin + static_cast<Frame>(std::floor(offset)), Frame{0}, project_limit - 1);
}

std::size_t Editor::trackAt(LayoutRect grid, double y) const {
    if (y < grid.y || y >= grid.y + grid.height) return timeline.tracks().size();
    return first_track + static_cast<std::size_t>((y - grid.y) / row_height);
}

void Editor::select(ClipId id, bool toggle) {
    const auto found = std::ranges::find(selection, id);
    if (toggle) {
        if (found == selection.end()) selection.push_back(id);
        else selection.erase(found);
    } else if (found == selection.end()) {
        selection.assign(1, id);
    } else {
        std::rotate(found, found + 1, selection.end());
    }
}

void Editor::addClip() {
    const auto& asset = timeline.assets()[chosen_asset - 1];
    for (std::size_t track = 0; track < timeline.tracks().size(); ++track) {
        if (timeline.tracks()[track].kind != asset.kind) continue;
        const auto clip = timeline.insert(chosen_asset, track, playhead, std::min(Frame{90}, asset.length));
        if (!clip) continue;
        selection.assign(1, *clip);
        status = L"Clip added";
        return;
    }
    status = L"No matching track is free at the playhead";
}

bool Editor::pressTimeline(LayoutRect area, LayoutPoint point, bool shift) {
    const auto grid = gridArea(area);
    if (point.x < grid.x || point.x >= grid.x + grid.width) return false;
    const auto time = frameAt(grid, point.x);
    if (point.y < grid.y) {
        drag = Drag{grid, point, point, Edit::scrub, {}, playhead};
        playhead = time;
        return true;
    }
    const auto track = trackAt(grid, point.y);
    if (track >= timeline.tracks().size()) return false;
    const auto clip = timeline.at(track, time);
    if (!clip) {
        if (!shift) selection.clear();
        playhead = time;
        return false;
    }
    select(clip->id, shift);
    if (shift) return false;
    const double inside = (point.x - grid.x) - static_cast<double>(clip->start - origin) * pixels_per_frame;
    const double width = static_cast<double>(clip->length) * pixels_per_frame;
    const double grip = std::min(8., width / 4);
    Edit edit = Edit::move;
    if (inside < grip) edit = Edit::trim_left;
    else if (width - inside < grip) edit = Edit::trim_right;
    drag = Drag{grid, point, point, edit, *clip, playhead};
    return true;
}

bool Editor::press(DockPaneId pane, LayoutRect area, LayoutPoint point, bool shift) {
    if (pane == timeline_pane) return pressTimeline(area, point, shift);
    if (pane == library_pane) {
        const auto count = timeline.assets().size();
        for (std::size_t index = 0; index < count; ++index) {
            if (contains(libraryRow(area, index), point)) chosen_asset = static_cast<AssetId>(index + 1);
        }
        if (contains(libraryRow(area, count), point)) addClip();
    } else if (pane == effects_pane) {
        if (const auto clip = selectedClip()) {
            for (std::size_t index = 0; index < effect_labels.size(); ++index) {
                if (contains(effectRow(area, index), point) && timeline.setEffect(clip->id, static_cast<Effect>(index)))
                    status = L"Preview effect updated";
            }
        }
    } else if (pane == audio_pane) {
        double y = 29;
        for (std::size_t index = 0; index < timeline.tracks().size(); ++index) {
            auto track = timeline.tracks()[index];
            if (track.kind != Kind::audio) continue;
            const auto actions = audioButtons(line(area, y + 23));
            y += 70;
            if (contains(actions[0], point)) track.gain = std::max(0, track.gain - 10);
            else if (contains(actions[1], point)) track.gain = std::min(100, track.gain + 10);
            else if (contains(actions[2], point)) track.mute = !track.mute;
            else if (contains(actions[3], point)) track.solo = !track.solo;
            else continue;
            require(timeline.setAudio(index, track.gain, track.mute, track.solo), "Apply audio track state");
        }
    }
    return false;
}

void Editor::motion(LayoutPoint point) {
    if (!drag) return;
    drag->current = point;
    if (drag->edit == Edit::scrub) playhead = frameAt(drag->grid, point.x);
}

void Editor::release(LayoutPoint point) {
    if (!drag) return;
    motion(point);
    const auto edit = *std::exchange(drag, std::nullopt);
    if (edit.edit == Edit::scrub || std::hypot(point.x - edit.start.x, point.y - edit.start.y) < 5) return;
    if (!contains(edit.grid, point)) {
        status = L"Edit canceled outside the timeline";
        return;
    }
    const auto track = trackAt(edit.grid, point.y);
    const auto delta = static_cast<Frame>(std::llround((point.x - edit.start.x) / pixels_per_frame));
    const auto& clip = edit.clip;
    bool accepted{};
    if (edit.edit == Edit::move)
        accepted = track < timeline.tracks().size() && timeline.move(selection, delta, static_cast<int>(track) - static_cast<int>(clip.track));
    else if (edit.edit == Edit::trim_left)
        accepted = timeline.trim(clip.id, clip.start + delta, clip.end());
    else
        accepted = timeline.trim(clip.id, clip.start, clip.end() + delta);
    status = accepted ? L"Timeline edit applied" : L"Edit would overlap a clip or exceed track or source bounds";
}

void Editor::cancel() {
    if (drag && drag->edit == Edit::scrub) playhead = drag->previous_playhead;
    drag.reset();
}

void Editor::wheel(DockPaneId pane, LayoutRect area, LayoutPoint point, int delta, bool zoom, bool vertical) {
    if (pane != timeline_pane || !delta) return;
    const auto grid = gridArea(area);
    const double step = delta / static_cast<double>(WHEEL_DELTA);
    if (zoom) {
        const auto local = std::clamp(point.x - grid.x, 0., grid.width);
        const auto anchor = static_cast<double>(origin) + local / pixels_per_frame;
        pixels_per_frame = std::clamp(pixels_per_frame * std::pow(1.25, step), .075, 16.);
        origin = std::clamp(static_cast<Frame>(std::llround(anchor - local / pixels_per_frame)), Frame{0}, project_limit - 1);
    } else if (vertical) {
        const auto next = static_cast<int>(first_track) - (delta > 0 ? 1 : -1);
        first_track = static_cast<std::size_t>(std::clamp(next, 0, static_cast<int>(timeline.tracks().size()) - 1));
    } else {
        origin = std::clamp(origin - static_cast<Frame>(std::llround(step * 72 / pixels_per_frame)), Frame{0}, project_limit - 1);
    }
}

void Editor::key(DockPaneId pane, WPARAM key) {
    if (pane != timeline_pane) return;
    if (key == VK_DELETE && timeline.erase(selection)) {
        selection.clear();
        status = L"Selected clips removed";
    } else if (key == VK_HOME) {
        origin = playhead = 0;
    } else if (key == VK_LEFT || key == VK_RIGHT) {
        playhead = std::clamp(playhead + (key == VK_RIGHT ? 1 : -1), Frame{0}, project_limit - 1);
    }
}

void Editor::paintTimeline(LayoutRect area, HDC dc, UINT dpi) const {
    const Painter draw{dc, dpi};
    const auto grid = gridArea(area);
    draw.text(line(area, 5, 23), L"30 fps    " + timeLabel(playhead) + L"    " + std::to_wstring(selection.size()) + L" selected");
    draw.fill({grid.x, grid.y - 15, grid.width, 15}, edge);
    const double bottom = grid.y + grid.height;
    const auto until = std::min(project_limit, origin + static_cast<Frame>(std::ceil(grid.width / pixels_per_frame)));
    for (std::size_t track = first_track; track < timeline.tracks().size(); ++track) {
        const auto y = grid.y + static_cast<double>(track - first_track) * row_height;
        if (y >= bottom) break;
        const auto height = std::min(row_height - 2, bottom - y);
        draw.fill({grid.x, y, grid.width, height}, raised);
        draw.text({area.x + 11, y, 44, height}, timeline.tracks()[track].name, muted);
        for (const auto& clip : timeline.visible(track, origin, until)) {
            const auto left = grid.x + static_cast<double>(std::max(origin, clip.start) - origin) * pixels_per_frame;
            const auto right = std::min(grid.x + grid.width, grid.x + static_cast<double>(clip.end() - origin) * pixels_per_frame);
            const bool selected = std::ranges::find(selection, clip.id) != selection.end();
            LayoutRect bounds{left, y + 3, right - left, height - 6};
            draw.fill(bounds, selected ? selection_color : timeline.tracks()[track].kind == Kind::video ? video_color : audio_color);
            if (selected) draw.fill({left, y + 3, bounds.width, 2}, accent);
            bounds.x += 6;
            bounds.width -= 9;
            draw.text(bounds, timeline.assets()[clip.asset - 1].name);
        }
    }
    Frame tick_step = frames_per_second;
    while (static_cast<double>(tick_step) * pixels_per_frame < 56) tick_step *= 2;
    for (Frame frame = ((origin + tick_step - 1) / tick_step) * tick_step; frame < until; frame += tick_step) {
        const auto x = grid.x + static_cast<double>(frame - origin) * pixels_per_frame;
        draw.fill({x, grid.y - 15, 1, 15}, muted);
        draw.text({x + 4, grid.y - 17, std::min(70., grid.x + grid.width - x - 4), 16}, timeLabel(frame));
    }
    if (playhead >= origin && playhead < until) {
        const auto x = grid.x + static_cast<double>(playhead - origin) * pixels_per_frame;
        if (x < grid.x + grid.width) draw.fill({x, grid.y - 16, 2, grid.height + 16}, accent);
    }
    if (drag && drag->edit != Edit::scrub && contains(grid, drag->current))
        draw.fill({drag->current.x, grid.y, 1, grid.height}, ink);
    draw.text(line(area, area.height - 25), status.empty() ? L"Drag to move or trim · Shift-click to select · Ctrl+wheel to zoom" : status, muted);
}

void Editor::paint(DockPaneId pane, LayoutRect area, HDC dc, UINT dpi) const {
    const Painter draw{dc, dpi};
    draw.fill(area, panel);
    const auto current = selectedClip();
    if (pane == timeline_pane) {
        paintTimeline(area, dc, dpi);
    } else if (pane == library_pane) {
        draw.text(line(area, 3), L"Sample assets", muted);
        for (std::size_t index = 0; index < timeline.assets().size(); ++index) {
            const auto& asset = timeline.assets()[index];
            draw.button(libraryRow(area, index), (asset.kind == Kind::video ? L"V  " : L"A  ") + asset.name,
                        index + 1 == chosen_asset);
        }
        draw.button(libraryRow(area, timeline.assets().size()), L"Add at playhead");
    } else if (pane == inspector_pane) {
        if (!current) {
            draw.text(line(area, 8), L"Select a clip", muted);
            return;
        }
        draw.text(line(area, 8), timeline.assets()[current->asset - 1].name, accent);
        draw.text(line(area, 39), L"Track   " + timeline.tracks()[current->track].name);
        draw.text(line(area, 63), L"Start   " + timeLabel(current->start));
        draw.text(line(area, 87), L"Length   " + timeLabel(current->length));
        draw.text(line(area, 111), L"Source in   " + timeLabel(current->source));
        draw.text(line(area, 135), L"Effect   " + std::wstring(effect_labels[static_cast<std::size_t>(current->effect)]));
    } else if (pane == effects_pane) {
        const bool video = current && timeline.tracks()[current->track].kind == Kind::video;
        draw.text(line(area, 9), video ? L"Preview color" : L"Select a video clip", muted);
        if (video) {
            for (std::size_t index = 0; index < effect_labels.size(); ++index)
                draw.button(effectRow(area, index), effect_labels[index], static_cast<std::size_t>(current->effect) == index);
        }
    } else if (pane == audio_pane) {
        draw.text(line(area, 4), L"Simulated mixer", muted);
        double y = 29;
        for (std::size_t index = 0; index < timeline.tracks().size(); ++index) {
            const auto& track = timeline.tracks()[index];
            if (track.kind != Kind::audio) continue;
            draw.text(line(area, y), track.name + L"    Gain " + std::to_wstring(track.gain) + L"%");
            const auto actions = audioButtons(line(area, y + 23));
            draw.button(actions[0], L"−");
            draw.button(actions[1], L"+");
            draw.button(actions[2], L"M", track.mute);
            draw.button(actions[3], L"S", track.solo);
            auto meter = line(area, y + 53, 5);
            draw.fill(meter, edge);
            meter.width *= timeline.audioLevel(index, playhead) / 100.;
            draw.fill(meter, accent);
            y += 70;
        }
    } else if (pane == preview_pane) {
        const auto visible = clipAtPlayhead();
        const auto image = previewArea(area);
#ifdef GUI_MEDIA_VIDEO
        if (video_preview) {
            const auto message = !visible ? L"No video at playhead" : visible->asset != 1 ? L"No file linked to this asset" : video_preview->status();
            draw.fill(image, raised);
            draw.text(line(area, 20), message, ink);
            if (visible) draw.text(line(area, area.height - 30), timeline.assets()[visible->asset - 1].name + L"    " + timeLabel(playhead), muted);
            return;
        }
#endif
        constexpr std::array colors{RGB(36, 82, 121), RGB(69, 75, 83), RGB(137, 77, 56)};
        draw.fill(image, visible ? colors[static_cast<std::size_t>(visible->effect)] : raised);
        draw.text(line(area, 20), L"Preview placeholder", ink);
        draw.text(line(area, area.height - 30), visible ? timeline.assets()[visible->asset - 1].name + L"    " + timeLabel(playhead) : L"No video at playhead", muted);
    }
}

} // namespace graphics_ui::example::media_editor
