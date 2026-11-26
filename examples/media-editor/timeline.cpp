#include "timeline.hpp"

#include <algorithm>
#include <iterator>
#include <limits>
#include <utility>

namespace graphics_ui::example::media_editor {

Timeline::Timeline(std::vector<Asset> assets, std::vector<Track> tracks)
    : library(std::move(assets)), channels(std::move(tracks)), lanes(channels.size()) {}

std::optional<Clip> Timeline::find(ClipId id) const {
    const auto found = positions.find(id);
    if (found == positions.end()) return {};
    return lanes[found->second.track].at(found->second.start);
}

Timeline::Lane::const_iterator Timeline::firstVisible(std::size_t track, Frame from) const {
    const auto& lane = lanes[track];
    auto next = lane.lower_bound(from);
    if (next == lane.begin()) return next;
    const auto previous = std::prev(next);
    return previous->second.end() > from ? previous : next;
}

std::optional<Clip> Timeline::at(std::size_t track, Frame time) const {
    if (track >= lanes.size() || time < 0 || time >= project_limit) return {};
    const auto clip = firstVisible(track, time);
    if (clip == lanes[track].end() || clip->first > time) return {};
    return clip->second;
}

std::vector<Clip> Timeline::visible(std::size_t track, Frame from, Frame to) const {
    std::vector<Clip> clips;
    if (track >= lanes.size() || to <= from) return clips;
    const auto& lane = lanes[track];
    for (auto clip = firstVisible(track, from); clip != lane.end() && clip->first < to; ++clip)
        clips.push_back(clip->second);
    return clips;
}

bool Timeline::valid(const Clip& clip) const {
    if (!clip.asset || clip.asset > library.size() || clip.track >= channels.size() || clip.start < 0 ||
        clip.start > project_limit || clip.length <= 0 || clip.length > project_limit - clip.start || clip.source < 0)
        return false;
    const auto& asset = library[clip.asset - 1];
    return asset.kind == channels[clip.track].kind && clip.source <= asset.length && clip.length <= asset.length - clip.source;
}

bool Timeline::vacant(const Clip& clip, std::span<const ClipId> ignored) const {
    const auto& lane = lanes[clip.track];
    for (auto other = firstVisible(clip.track, clip.start); other != lane.end() && other->first < clip.end(); ++other) {
        if (!std::binary_search(ignored.begin(), ignored.end(), other->second.id)) return false;
    }
    return true;
}

std::optional<ClipId> Timeline::insert(AssetId asset, std::size_t track, Frame start, Frame length, Frame source) {
    if (last_id == std::numeric_limits<ClipId>::max()) return {};
    const Clip clip{last_id + 1, asset, track, start, length, source};
    if (!valid(clip) || !vacant(clip, {})) return {};
    auto& lane = lanes[track];
    const auto inserted = lane.emplace(start, clip).first;
    try {
        positions.emplace(clip.id, Position{track, start});
    } catch (...) {
        lane.erase(inserted);
        throw;
    }
    return ++last_id;
}

bool Timeline::move(std::span<const ClipId> ids, Frame delta, int track_delta) {
    if (ids.empty() || delta < -project_limit || delta > project_limit) return false;
    std::vector<ClipId> sorted(ids.begin(), ids.end());
    std::ranges::sort(sorted);
    if (std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end()) return false;
    struct Edit { Position from; Clip clip; };
    std::vector<Edit> edits;
    edits.reserve(ids.size());
    for (const auto id : sorted) {
        auto clip = find(id);
        if (!clip) return false;
        const Position from{clip->track, clip->start};
        const auto destination = static_cast<Frame>(from.track) + track_delta;
        if (destination < 0 || std::cmp_greater_equal(destination, lanes.size())) return false;
        clip->track = static_cast<std::size_t>(destination);
        clip->start += delta;
        if (!valid(*clip) || !vacant(*clip, sorted)) return false;
        edits.push_back({from, *clip});
    }
    // The same time and track deltas preserve the moving clips' relative intervals.
    // Extract all of them before publishing, since their new positions can use old keys.
    std::vector<Lane::node_type> nodes;
    nodes.reserve(edits.size());
    for (const auto& edit : edits) nodes.push_back(lanes[edit.from.track].extract(edit.from.start));
    for (std::size_t index = 0; index < edits.size(); ++index) {
        const auto& clip = edits[index].clip;
        nodes[index].key() = clip.start;
        nodes[index].mapped() = clip;
        lanes[clip.track].insert(std::move(nodes[index]));
        positions.at(clip.id) = Position{clip.track, clip.start};
    }
    return true;
}

bool Timeline::trim(ClipId id, Frame start, Frame end) {
    auto clip = find(id);
    if (!clip || start < 0 || start >= end || end > project_limit) return false;
    const auto previous = clip->start;
    const auto source_delta = start - previous;
    // Bound the sum before changing either index.
    if (source_delta > 0 && source_delta > library[clip->asset - 1].length - clip->source) return false;
    clip->source += source_delta;
    clip->start = start;
    clip->length = end - start;
    if (!valid(*clip) || !vacant(*clip, std::span(&id, 1))) return false;
    auto& lane = lanes[clip->track];
    auto node = lane.extract(previous);
    node.key() = start;
    node.mapped() = *clip;
    lane.insert(std::move(node));
    positions.at(id).start = start;
    return true;
}

bool Timeline::erase(std::span<const ClipId> ids) {
    if (ids.empty()) return false;
    auto sorted = std::vector<ClipId>(ids.begin(), ids.end());
    std::ranges::sort(sorted);
    if (std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end() ||
        !std::ranges::all_of(sorted, [this](ClipId id) { return positions.contains(id); })) return false;
    for (const auto id : sorted) {
        const auto position = positions.find(id);
        lanes[position->second.track].erase(position->second.start);
        positions.erase(position);
    }
    return true;
}

bool Timeline::setEffect(ClipId id, Effect effect) {
    const auto found = positions.find(id);
    if (found == positions.end() || (effect != Effect::original && effect != Effect::monochrome && effect != Effect::warm))
        return false;
    auto& clip = lanes[found->second.track].at(found->second.start);
    if (library[clip.asset - 1].kind != Kind::video) return false;
    clip.effect = effect;
    return true;
}

bool Timeline::setAudio(std::size_t track, int gain, bool mute, bool solo) {
    if (track >= channels.size() || channels[track].kind != Kind::audio || gain < 0 || gain > 100) return false;
    auto& state = channels[track];
    state.gain = gain;
    state.mute = mute;
    state.solo = solo;
    return true;
}

int Timeline::audioLevel(std::size_t track, Frame playhead) const {
    if (track >= channels.size()) return 0;
    const auto& state = channels[track];
    if (state.kind != Kind::audio || state.mute ||
        (!state.solo && std::ranges::any_of(channels, &Track::solo))) return 0;
    const auto clip = at(track, playhead);
    return clip ? std::clamp(library[clip->asset - 1].nominal_level, 0, 100) * std::clamp(state.gain, 0, 100) / 100 : 0;
}

} // namespace graphics_ui::example::media_editor
