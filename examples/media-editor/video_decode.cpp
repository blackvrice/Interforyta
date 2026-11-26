#include "video_decode.hpp"
#include "../docking/win32_content.hpp"

#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <bit>
#include <utility>

namespace graphics_ui::example::media_editor {
namespace {
using Microsoft::WRL::ComPtr;
constexpr DWORD stream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
constexpr DWORD all_streams = static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS);
constexpr DWORD media_source = static_cast<DWORD>(MF_SOURCE_READER_MEDIASOURCE);
constexpr LONGLONG ticks_per_second = 10'000'000;
constexpr std::uint32_t dimension_limit = 4096;

void checkedHr(HRESULT status, const char* operation) {
    if (FAILED(status)) throw std::runtime_error(std::string(operation) + " (HRESULT " + std::to_string(status) + ')');
}

struct MediaRuntime {
    MediaRuntime() {
        checkedHr(CoInitializeEx(nullptr, COINIT_MULTITHREADED | COINIT_DISABLE_OLE1DDE), "Initialize COM for decoding");
        const auto status = MFStartup(MF_VERSION, MFSTARTUP_LITE);
        if (FAILED(status)) CoUninitialize();
        checkedHr(status, "Start Media Foundation");
    }
    ~MediaRuntime() { MFShutdown(); CoUninitialize(); }
};

class Reader {
public:
    explicit Reader(const std::filesystem::path& path) {
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error)) throw std::runtime_error("Video file is unavailable");
        ComPtr<IMFAttributes> options;
        checkedHr(MFCreateAttributes(&options, 1), "Create Source Reader options");
        checkedHr(options->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE), "Enable RGB32 conversion");
        checkedHr(MFCreateSourceReaderFromURL(path.c_str(), options.Get(), &reader), "Open the video file");
        checkedHr(reader->SetStreamSelection(all_streams, FALSE), "Disable unneeded streams");
        checkedHr(reader->SetStreamSelection(stream, TRUE), "Select the first video stream");
        ComPtr<IMFMediaType> output;
        checkedHr(MFCreateMediaType(&output), "Create RGB32 media type");
        checkedHr(output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video), "Set video major type");
        checkedHr(output->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32), "Set RGB32 output");
        checkedHr(reader->SetCurrentMediaType(stream, nullptr, output.Get()), "Set video decoder output");
        readFormat();
        PROPVARIANT value{};
        if (SUCCEEDED(reader->GetPresentationAttribute(media_source, MF_PD_DURATION, &value)) &&
            value.vt == VT_UI8) duration = value.uhVal.QuadPart;
        PropVariantClear(&value);
    }

    std::optional<DecodedVideo> decode(VideoKey key, std::stop_token stop) {
        const auto target = key.source * ticks_per_second / frames_per_second;
        if (target < 0 || (duration && std::cmp_greater_equal(target, duration))) return std::nullopt;
        PROPVARIANT position{};
        position.vt = VT_I8;
        position.hVal.QuadPart = target;
        checkedHr(reader->SetCurrentPosition(GUID_NULL, position), "Seek to clip source time");

        // The source can seek to an earlier keyframe. The result belongs to the sample interval
        // containing the requested time, with the next timestamp used if duration is unavailable.
        ComPtr<IMFSample> candidate;
        auto candidate_time = target;
        for (unsigned count = 0; count < 360 && !stop.stop_requested(); ++count) {
            DWORD flags{};
            LONGLONG at{};
            ComPtr<IMFSample> sample;
            checkedHr(reader->ReadSample(stream, 0, nullptr, &flags, &at, &sample), "Decode video sample");
            if (flags & MF_SOURCE_READERF_ERROR) throw std::runtime_error("Video decoder reported a stream error");
            if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
                if (candidate && at > target) return convert(candidate.Get(), candidate_time, key.effect);
                candidate.Reset();
                readFormat();
            }
            if (sample) {
                if (at > target && candidate) return convert(candidate.Get(), candidate_time, key.effect);
                if (at >= target) return convert(sample.Get(), at, key.effect);
                LONGLONG length{};
                if (SUCCEEDED(sample->GetSampleDuration(&length)) && length > target - at)
                    return convert(sample.Get(), at, key.effect);
                candidate = std::move(sample);
                candidate_time = at;
            }
            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
                if (candidate && duration) return convert(candidate.Get(), candidate_time, key.effect);
                return std::nullopt;
            }
        }
        if (stop.stop_requested()) return std::nullopt;
        throw std::runtime_error("Video seek exceeded the sample budget");
    }

private:
    ComPtr<IMFSourceReader> reader;
    UINT32 width{}, height{};
    LONG default_stride{};
    UINT64 duration{};

    void readFormat() {
        ComPtr<IMFMediaType> type;
        checkedHr(reader->GetCurrentMediaType(stream, &type), "Read decoded output type");
        GUID format{};
        checkedHr(type->GetGUID(MF_MT_SUBTYPE, &format), "Read decoded pixel format");
        checkedHr(MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &width, &height), "Read video dimensions");
        if (format != MFVideoFormat_RGB32 || !width || !height || width > dimension_limit || height > dimension_limit)
            throw std::runtime_error("Video preview requires RGB32 and dimensions up to 4096 pixels");
        UINT32 stride{};
        if (SUCCEEDED(type->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride))) default_stride = std::bit_cast<LONG>(stride);
        else checkedHr(MFGetStrideForBitmapInfoHeader(format.Data1, width, &default_stride), "Determine RGB32 stride");
    }

    void copyRows(DecodedVideo& frame, const BYTE* buffer, DWORD length, std::int64_t row, LONG stride, Effect effect) const {
        const auto row_bytes = std::int64_t{width} * 4;
        const auto pitch = std::int64_t{stride};
        const auto last = row + pitch * (height - 1);
        if (!buffer || std::max(pitch, -pitch) < row_bytes || std::min(row, last) < 0 || std::max(row, last) + row_bytes > length)
            throw std::runtime_error("Decoded video has an invalid RGB32 stride or buffer length");
        frame.pixels.resize(static_cast<std::size_t>(row_bytes) * height);
        for (std::size_t y = 0; y < height; ++y, row += pitch) {
            const auto* source = buffer + row;
            auto* output = frame.pixels.data() + y * static_cast<std::size_t>(row_bytes);
            for (std::size_t x = 0; x < width; ++x, source += 4, output += 4) {
                int red = source[2], green = source[1], blue = source[0];
                if (effect == Effect::monochrome) red = green = blue = (54 * red + 183 * green + 19 * blue + 128) / 256;
                else if (effect == Effect::warm) { red = std::min(red + 24, 255); blue = std::max(blue - 20, 0); }
                output[0] = static_cast<std::byte>(red);
                output[1] = static_cast<std::byte>(green);
                output[2] = static_cast<std::byte>(blue);
                output[3] = std::byte{255};
            }
        }
    }

    DecodedVideo convert(IMFSample* sample, LONGLONG at, Effect effect) const {
        ComPtr<IMFMediaBuffer> buffer;
        checkedHr(sample->ConvertToContiguousBuffer(&buffer), "Get the decoded video buffer");
        DecodedVideo frame{width, height, at, {}};
        ComPtr<IMF2DBuffer2> two_dimensional;
        if (SUCCEEDED(buffer.As(&two_dimensional))) {
            BYTE *scan{}, *start{};
            DWORD length{};
            LONG stride{};
            checkedHr(two_dimensional->Lock2DSize(MF2DBuffer_LockFlags_Read, &scan, &stride, &start, &length), "Lock decoded RGB32 rows");
            struct Unlock { IMF2DBuffer2* buffer; ~Unlock() { buffer->Unlock2D(); } } unlock{two_dimensional.Get()};
            const auto origin = reinterpret_cast<std::uintptr_t>(start), top = reinterpret_cast<std::uintptr_t>(scan);
            if (top < origin || top - origin > length) throw std::runtime_error("Decoded row zero is outside the buffer");
            copyRows(frame, start, length, static_cast<std::int64_t>(top - origin), stride, effect);
        } else {
            BYTE* bytes{};
            DWORD length{};
            checkedHr(buffer->Lock(&bytes, nullptr, &length), "Lock packed RGB32 data");
            struct Unlock { IMFMediaBuffer* buffer; ~Unlock() { buffer->Unlock(); } } unlock{buffer.Get()};
            const auto first = default_stride < 0 ? -std::int64_t{default_stride} * (height - 1) : 0;
            copyRows(frame, bytes, length, first, default_stride, effect);
        }
        return frame;
    }
};
} // namespace

DecodeWorker::DecodeWorker(std::filesystem::path input, HWND owner)
    : path(std::move(input)), notify(owner), worker([this](std::stop_token stop) { run(stop); }) {}

DecodeWorker::~DecodeWorker() {
    worker.request_stop();
    worker.join();
}

void DecodeWorker::request(std::optional<VideoKey> key) {
    {
        const std::scoped_lock lock(mutex);
        ++revision;
        pending = key;
        ready.reset();
    }
    wake.notify_one();
}

std::optional<DecodeResult> DecodeWorker::take() {
    const std::scoped_lock lock(mutex);
    return std::exchange(ready, std::nullopt);
}

void DecodeWorker::run(std::stop_token stop) {
    std::optional<MediaRuntime> runtime;
    std::optional<Reader> reader;
    while (!stop.stop_requested()) {
        std::unique_lock lock(mutex);
        if (!wake.wait(lock, stop, [this] { return pending.has_value(); })) return;
        const auto key = *std::exchange(pending, std::nullopt);
        const auto opened_revision = revision;
        lock.unlock();

        DecodeResult result{key, {}, {}};
        try {
            if (!runtime) runtime.emplace();
            if (!reader) reader.emplace(path);
            result.frame = reader->decode(key, stop);
        } catch (const std::exception& failure) {
            reader.reset();
            result.error = failure.what();
        }
        lock.lock();
        if (!stop.stop_requested() && opened_revision == revision) {
            ready = std::move(result);
            PostMessageW(notify, docking::refresh_content, 0, 0);
        }
    }
}

} // namespace graphics_ui::example::media_editor
