#pragma once

#include "timeline.hpp"

#include <windows.h>

#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <thread>

namespace graphics_ui::example::media_editor {

struct VideoKey {
    Frame source;
    Effect effect;
    bool operator==(const VideoKey&) const = default;
};

struct DecodedVideo {
    std::uint32_t width{}, height{};
    std::int64_t timestamp{}; // Media Foundation 100 ns presentation time.
    std::vector<std::byte> pixels; // Top-down, packed, opaque RGBA8.
};

struct DecodeResult {
    VideoKey key;
    std::optional<DecodedVideo> frame;
    std::string error;
};

class DecodeWorker {
public:
    DecodeWorker(std::filesystem::path path, HWND notify);
    ~DecodeWorker();
    DecodeWorker(const DecodeWorker&) = delete;
    DecodeWorker& operator=(const DecodeWorker&) = delete;

    void request(std::optional<VideoKey> key);
    [[nodiscard]] std::optional<DecodeResult> take();

private:
    void run(std::stop_token stop);

    const std::filesystem::path path;
    const HWND notify;
    std::mutex mutex;
    std::condition_variable_any wake;
    std::uint64_t revision{};
    std::optional<VideoKey> pending;
    std::optional<DecodeResult> ready;
    std::jthread worker;
};

} // namespace graphics_ui::example::media_editor
