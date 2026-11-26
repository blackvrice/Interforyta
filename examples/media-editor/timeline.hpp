#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace graphics_ui::example::media_editor {

using Frame = std::int64_t;
using AssetId = std::uint32_t;
using ClipId = std::uint32_t;
inline constexpr Frame frames_per_second = 30;
inline constexpr Frame project_limit = 24 * 60 * 60 * frames_per_second;

enum class Kind { video, audio };
enum class Effect { original, monochrome, warm };

struct Asset {
    std::wstring name;
    Kind kind;
    Frame length;
    int nominal_level{};
};

struct Track {
    std::wstring name;
    Kind kind;
    int gain{100};
    bool mute{}, solo{};
};

struct Clip {
    ClipId id{};
    AssetId asset{};
    std::size_t track{};
    Frame start{}, length{}, source{};
    Effect effect{};
    [[nodiscard]] Frame end() const { return start + length; }
    bool operator==(const Clip&) const = default;
};

class Timeline {
public:
    Timeline(std::vector<Asset> assets, std::vector<Track> tracks);

    [[nodiscard]] std::span<const Asset> assets() const { return library; }
    [[nodiscard]] std::span<const Track> tracks() const { return channels; }
    [[nodiscard]] std::size_t size() const { return positions.size(); }
    [[nodiscard]] std::optional<Clip> find(ClipId id) const;
    [[nodiscard]] std::optional<Clip> at(std::size_t track, Frame time) const;
    [[nodiscard]] std::vector<Clip> visible(std::size_t track, Frame from, Frame to) const;

    [[nodiscard]] std::optional<ClipId> insert(AssetId asset, std::size_t track, Frame start, Frame length, Frame source = 0);
    [[nodiscard]] bool move(std::span<const ClipId> ids, Frame delta, int track_delta = 0);
    [[nodiscard]] bool trim(ClipId id, Frame start, Frame end);
    [[nodiscard]] bool erase(std::span<const ClipId> ids);
    [[nodiscard]] bool setEffect(ClipId id, Effect effect);
    [[nodiscard]] bool setAudio(std::size_t track, int gain, bool mute, bool solo);
    [[nodiscard]] int audioLevel(std::size_t track, Frame playhead) const;

private:
    using Lane = std::map<Frame, Clip>;
    struct Position { std::size_t track; Frame start; };

    std::vector<Asset> library;
    std::vector<Track> channels;
    std::vector<Lane> lanes;
    std::unordered_map<ClipId, Position> positions;
    ClipId last_id{};

    [[nodiscard]] bool valid(const Clip& clip) const;
    [[nodiscard]] bool vacant(const Clip& clip, std::span<const ClipId> ignored) const;
    [[nodiscard]] Lane::const_iterator firstVisible(std::size_t track, Frame from) const;
};

} // namespace graphics_ui::example::media_editor
