#include <graphics-ui/core/text.hpp>

#include <windows.h>
#include <dwrite_3.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <string>

namespace {
using Microsoft::WRL::ComPtr;
using graphics_ui::core::textBoundaries;

void require(bool condition, std::string_view what) {
    if (!condition) throw std::runtime_error(std::string(what));
}

void check(HRESULT result, std::string_view what) {
    if (FAILED(result)) throw std::runtime_error(std::string(what) + " (HRESULT " + std::to_string(result) + ")");
}

std::wstring utf16(std::string_view utf8) {
    const auto bytes = static_cast<int>(utf8.size());
    const auto length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), bytes, nullptr, 0);
    require(length > 0, "DirectWrite probe converted no UTF-16 units");
    std::wstring wide(length, L'\0');
    require(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), bytes, wide.data(), length) == length,
            "DirectWrite probe UTF-16 conversion changed length");
    return wide;
}

std::string familyName(IDWriteFontFace& face) {
    ComPtr<IDWriteFontFace3> advanced;
    check(face.QueryInterface(IID_PPV_ARGS(advanced.GetAddressOf())), "Read shaped font face");
    ComPtr<IDWriteLocalizedStrings> names;
    check(advanced->GetFamilyNames(&names), "Read shaped font family");
    UINT32 index{}, length{};
    BOOL english{};
    check(names->FindLocaleName(L"en-us", &index, &english), "Find English font family name");
    if (!english) index = 0;
    check(names->GetStringLength(index, &length), "Read font name length");
    std::wstring wide(length + 1, L'\0');
    check(names->GetString(index, wide.data(), length + 1), "Read font name");
    const auto bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), length, nullptr, 0, nullptr, nullptr);
    require(bytes > 0, "No UTF-8 font family name");
    std::string name(bytes, '\0');
    require(WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), length, name.data(), bytes, nullptr, nullptr) == bytes,
            "UTF-8 font family conversion changed length");
    return name;
}

struct GlyphRun {
    std::string family;
    UINT32 utf16_start, utf16_length, bidi;
    float x, advance;
    std::vector<UINT16> glyphs, cluster_map;
};

class Recorder final : public IDWriteTextRenderer {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) noexcept override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IDWritePixelSnapping) && iid != __uuidof(IDWriteTextRenderer))
            return E_NOINTERFACE;
        *object = static_cast<IDWriteTextRenderer*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() noexcept override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() noexcept override { return --references_; }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* out) noexcept override { *out = TRUE; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* out) noexcept override {
        *out = {1, 0, 0, 1, 0, 0};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* out) noexcept override { *out = 1; return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT x, FLOAT, DWRITE_MEASURING_MODE,
        const DWRITE_GLYPH_RUN* run, const DWRITE_GLYPH_RUN_DESCRIPTION* description, IUnknown*) noexcept override try {
        require(run && description && description->clusterMap && run->fontFace && run->glyphCount > 0 &&
                run->glyphIndices && run->glyphAdvances, "DirectWrite returned an incomplete glyph run");
        const auto advance = std::accumulate(run->glyphAdvances, run->glyphAdvances + run->glyphCount, 0.0f);
        require(std::isfinite(x) && std::isfinite(advance) && advance >= 0, "DirectWrite returned invalid glyph advance");
        runs.push_back({familyName(*run->fontFace), description->textPosition, description->stringLength, run->bidiLevel,
                        x, advance, {run->glyphIndices, run->glyphIndices + run->glyphCount},
                        {description->clusterMap, description->clusterMap + description->stringLength}});
        return S_OK;
    } catch (...) {
        failure = std::current_exception();
        return E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) noexcept override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) noexcept override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL, IUnknown*) noexcept override { return E_NOTIMPL; }

    std::vector<GlyphRun> runs;
    std::exception_ptr failure;

private:
    ULONG references_ = 1;
};

struct Sample {
    std::string_view id, utf8;
    std::size_t graphemes;
    bool rtl{}, fallback{}, missing{};
};

constexpr std::array cases{
    Sample{"latin", "office", 6},
    Sample{"combining", "e\u0301", 1},
    Sample{"hangul", "\ud55c\uae00", 2, false, true},
    Sample{"jamo", "\u1112\u1161\u11ab", 1},
    Sample{"arabic", "\u0633\u0644\u0627\u0645", 4, true},
    Sample{"mixed-bidi", "A \u0633\u0644\u0627\u0645 Z", 8, true},
    Sample{"indic", "\u0915\u094d\u0937\u093f", 1, false, true},
    Sample{"emoji-zwj", "\U0001f469\u200d\U0001f4bb", 1, false, true},
    Sample{"missing", "\U0010ffff", 1, false, false, true},
};

template<class Range>
void arrayJson(const Range& values) {
    std::cout << '[';
    bool first = true;
    for (const auto value : values) {
        if (!first) std::cout << ',';
        std::cout << value;
        first = false;
    }
    std::cout << ']';
}

void observe(IDWriteFactory& factory, const Sample& sample) {
    const auto boundaries = textBoundaries(sample.utf8).value();
    require(boundaries.graphemes.size() == sample.graphemes + 1, "Core probe grapheme count changed");
    const auto wide = utf16(sample.utf8);
    ComPtr<IDWriteTextFormat> format;
    check(factory.CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
          DWRITE_FONT_STRETCH_NORMAL, 32, L"en-US", &format), "Create DirectWrite format");
    check(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP), "Set DirectWrite no wrap");
    ComPtr<IDWriteTextLayout> layout;
    check(factory.CreateTextLayout(wide.data(), static_cast<UINT32>(wide.size()), format.Get(), 640, 120, &layout),
          "Create DirectWrite layout");
    std::vector<DWRITE_CLUSTER_METRICS> clusters(wide.size());
    UINT32 count{};
    check(layout->GetClusterMetrics(clusters.data(), static_cast<UINT32>(clusters.size()), &count), "Read DirectWrite clusters");
    std::vector<UINT16> lengths;
    for (UINT32 i = 0; i < count; ++i) lengths.push_back(clusters[i].length);
    require(std::accumulate(lengths.begin(), lengths.end(), std::size_t{0}) == wide.size(), "DirectWrite clusters lost UTF-16 units");

    Recorder recorder;
    const auto drawn = layout->Draw(nullptr, &recorder, 0, 0);
    if (recorder.failure) std::rethrow_exception(recorder.failure);
    check(drawn, "Record DirectWrite glyph runs");
    require(!recorder.runs.empty(), "DirectWrite did not shape any glyph run");
    bool rtl{}, fallback{}, missing{};
    for (const auto& run : recorder.runs) {
        rtl |= (run.bidi & 1) != 0;
        fallback |= run.family != "Segoe UI";
        missing |= std::ranges::find(run.glyphs, UINT16{0}) != run.glyphs.end();
        require(run.utf16_start + run.utf16_length <= wide.size() &&
                std::ranges::all_of(run.cluster_map, [&](UINT16 index) { return index < run.glyphs.size(); }),
                "DirectWrite returned an out-of-range source or glyph cluster index");
    }
    require(rtl == sample.rtl && (!sample.fallback || fallback) && missing == sample.missing,
            "Unexpected DirectWrite direction, fallback or missing glyph in " + std::string(sample.id));
    std::cout << "{\"case\":" << std::quoted(sample.id) << ",\"text\":" << std::quoted(sample.utf8)
              << ",\"utf16_length\":" << wide.size() << ",\"scalar_bytes\":";
    arrayJson(boundaries.scalars);
    std::cout << ",\"grapheme_bytes\":";
    arrayJson(boundaries.graphemes);
    std::cout << ",\"native_utf16_cluster_lengths\":";
    arrayJson(lengths);
    std::cout << ",\"runs\":[";
    for (std::size_t i = 0; i < recorder.runs.size(); ++i) {
        const auto& run = recorder.runs[i];
        if (i) std::cout << ',';
        std::cout << "{\"family\":" << std::quoted(run.family) << ",\"utf16_start\":" << run.utf16_start
                  << ",\"utf16_length\":" << run.utf16_length << ",\"bidi_level\":" << run.bidi
                  << ",\"x\":" << run.x << ",\"advance\":" << run.advance << ",\"glyph_ids\":";
        arrayJson(run.glyphs);
        std::cout << ",\"utf16_cluster_map\":";
        arrayJson(run.cluster_map);
        std::cout << '}';
    }
    std::cout << "]}\n";
}
}

int main() {
    try {
        ComPtr<IDWriteFactory> factory;
        check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory),
              reinterpret_cast<IUnknown**>(factory.GetAddressOf())), "Create DirectWrite factory");
        for (const auto& sample : cases) observe(*factory.Get(), sample);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
