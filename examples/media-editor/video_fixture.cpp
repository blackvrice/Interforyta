#include "video_fixture.hpp"
#include "../headless/example.hpp"

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <array>

namespace graphics_ui::example::media_editor {
namespace {
using Microsoft::WRL::ComPtr;
constexpr LONGLONG ticks = 10'000'000;

void check(HRESULT status, const char* step) {
    if (FAILED(status)) throw std::runtime_error(std::string(step) + " (HRESULT " + std::to_string(status) + ')');
}

struct EncoderRuntime {
    EncoderRuntime() {
        check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "Initialize COM for the fixture");
        const auto status = MFStartup(MF_VERSION);
        if (FAILED(status)) CoUninitialize();
        check(status, "Start Media Foundation for the fixture");
    }
    ~EncoderRuntime() { MFShutdown(); CoUninitialize(); }
};

ComPtr<IMFMediaType> fixtureType(REFGUID format) {
    ComPtr<IMFMediaType> type;
    check(MFCreateMediaType(&type), "Create fixture media type");
    check(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video), "Set fixture video major type");
    check(type->SetGUID(MF_MT_SUBTYPE, format), "Set fixture video subtype");
    check(type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive), "Set progressive fixture video");
    check(MFSetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, fixture_width, fixture_height), "Set fixture extent");
    check(MFSetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, frames_per_second, 1), "Set fixture frame rate");
    check(MFSetAttributeRatio(type.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1), "Set square fixture pixels");
    return type;
}
} // namespace

core::RenderColor fixtureColor(Frame frame, bool right, bool bottom) {
    constexpr std::array<core::RenderColor, 4> early{{{210, 32, 28, 255}, {28, 191, 47, 255},
                                                      {28, 50, 202, 255}, {204, 172, 42, 255}}};
    constexpr std::array<core::RenderColor, 4> late{{{39, 172, 185, 255}, {182, 44, 198, 255},
                                                     {199, 97, 32, 255}, {54, 105, 173, 255}}};
    return (frame < 30 ? early : late)[(bottom ? 2 : 0) + (right ? 1 : 0)];
}

void encodeVideoFixture(const std::filesystem::path& file) {
    require(!std::filesystem::exists(file), "The video fixture destination already exists");
    const EncoderRuntime runtime;
    ComPtr<IMFSinkWriter> writer;
    check(MFCreateSinkWriterFromURL(file.c_str(), nullptr, nullptr, &writer), "Create the MP4 fixture sink");
    const auto output = fixtureType(MFVideoFormat_H264);
    check(output->SetUINT32(MF_MT_AVG_BITRATE, 750'000), "Set H.264 fixture bit rate");
    DWORD stream{};
    check(writer->AddStream(output.Get(), &stream), "Add H.264 fixture stream");
    const auto input = fixtureType(MFVideoFormat_RGB32);
    check(input->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(-fixture_width * 4)), "Set bottom-up RGB32 source");
    check(writer->SetInputMediaType(stream, input.Get(), nullptr), "Set fixture RGB32 input");
    check(writer->BeginWriting(), "Start H.264 fixture encoding");
    constexpr DWORD bytes = fixture_width * fixture_height * 4;
    for (Frame frame = 0; frame < 60; ++frame) {
        ComPtr<IMFMediaBuffer> buffer;
        check(MFCreateMemoryBuffer(bytes, &buffer), "Allocate fixture pixels");
        BYTE* data{};
        check(buffer->Lock(&data, nullptr, nullptr), "Lock fixture pixels");
        for (int y = 0; y < fixture_height; ++y) {
            for (int x = 0; x < fixture_width; ++x) {
                const auto color = fixtureColor(frame, x >= fixture_width / 2, y >= fixture_height / 2);
                auto* pixel = data + ((fixture_height - 1 - y) * fixture_width + x) * 4;
                pixel[0] = color.blue;
                pixel[1] = color.green;
                pixel[2] = color.red;
                pixel[3] = 255;
            }
        }
        check(buffer->Unlock(), "Unlock fixture pixels");
        check(buffer->SetCurrentLength(bytes), "Publish fixture pixel bytes");
        ComPtr<IMFSample> sample;
        check(MFCreateSample(&sample), "Create fixture sample");
        check(sample->AddBuffer(buffer.Get()), "Attach fixture pixels");
        const auto start = frame * ticks / frames_per_second;
        check(sample->SetSampleTime(start), "Set fixture timestamp");
        check(sample->SetSampleDuration((frame + 1) * ticks / frames_per_second - start), "Set fixture frame duration");
        check(writer->WriteSample(stream, sample.Get()), "Encode a fixture frame");
    }
    check(writer->Finalize(), "Finalize the MP4 fixture");
}

} // namespace graphics_ui::example::media_editor
