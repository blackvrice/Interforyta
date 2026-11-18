#include "draw_plan.hpp"
#include <windows.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <exception>

namespace graphics_ui::sdk_study {
namespace {
using Microsoft::WRL::ComPtr;

void require(HRESULT status, std::string_view operation) {
    if (FAILED(status)) throw std::runtime_error(std::string(operation) + " HRESULT=" + std::to_string(status));
}

std::wstring utf16(std::string_view input) {
    const int length = static_cast<int>(input.size());
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(), length, nullptr, 0);
    if (!size || input.contains('\0')) throw std::invalid_argument("Invalid UTF-8 for SDK text");
    std::wstring wide(size, L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(), length, wide.data(), size) != size)
        throw std::runtime_error("DirectWrite UTF-8 conversion failed");
    return wide;
}

struct DirectWrite {
    ComPtr<IDWriteFactory> factory;
    ComPtr<IDWriteTextFormat> format;
    DirectWrite() {
        require(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory),
                                    reinterpret_cast<IUnknown**>(factory.GetAddressOf())), "Create DirectWrite factory");
        require(factory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                          DWRITE_FONT_STRETCH_NORMAL, 16.0f, L"ko-KR", &format), "Create DirectWrite format");
        require(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP), "Set no-wrap text policy");
    }
};

class Rasterizer final : public IDWriteTextRenderer {
    IDWriteFactory& factory_;
    Rect clip_;
    ULONG references_ = 1;
public:
    std::vector<GlyphRun> runs;
    std::exception_ptr error;
    Rasterizer(IDWriteFactory& factory, Rect clip) : factory_(factory), clip_(clip) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) noexcept override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IDWritePixelSnapping) && iid != __uuidof(IDWriteTextRenderer))
            return E_NOINTERFACE;
        *object = static_cast<IDWriteTextRenderer*>(this);
        AddRef();
        return S_OK;
    }
    // IDWriteTextLayout::Draw is synchronous. The caller owns the initial reference.
    ULONG STDMETHODCALLTYPE AddRef() noexcept override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() noexcept override { return --references_; }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* out) noexcept override { *out = FALSE; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* out) noexcept override {
        *out = {1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* out) noexcept override { *out = 1.0f; return S_OK; }

    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE mode,
        const DWRITE_GLYPH_RUN* run, const DWRITE_GLYPH_RUN_DESCRIPTION* description, IUnknown*) noexcept override try {
        ComPtr<IDWriteGlyphRunAnalysis> analysis;
        require(factory_.CreateGlyphRunAnalysis(run, 1.0f, nullptr, DWRITE_RENDERING_MODE_ALIASED, mode, x, y, &analysis),
                "Create glyph analysis");
        constexpr auto texture = DWRITE_TEXTURE_ALIASED_1x1;
        RECT bounds{};
        require(analysis->GetAlphaTextureBounds(texture, &bounds), "Read glyph coverage bounds");
        const auto area = intersect(clip_, {bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top});
        if (!area.width || !area.height) return S_OK;
        bounds = {area.x, area.y, area.x + area.width, area.y + area.height};
        GlyphRun next{area, std::vector<std::uint8_t>(std::size_t(area.width) * area.height), run->glyphCount};
        require(analysis->CreateAlphaTexture(texture, &bounds, next.coverage.data(), static_cast<UINT32>(next.coverage.size())),
                "Rasterize glyph coverage");
        if (std::none_of(next.coverage.begin(), next.coverage.end(), [](auto value) { return value != 0; })) return S_OK;
        if (description && description->string) {
            const std::wstring_view text(description->string, description->stringLength);
            next.hangul = static_cast<unsigned>(std::count_if(text.begin(), text.end(), [](wchar_t unit) {
                return unit >= 0xac00 && unit <= 0xd7a3;
            }));
            if (next.hangul && std::find(run->glyphIndices, run->glyphIndices + run->glyphCount, UINT16{0}) !=
                                   run->glyphIndices + run->glyphCount)
                throw std::runtime_error("DirectWrite Hangul fallback did not resolve a glyph");
        }
        runs.push_back(std::move(next));
        return S_OK;
    } catch (...) {
        error = std::current_exception();
        return E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) noexcept override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) noexcept override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL, IUnknown*) noexcept override { return E_NOTIMPL; }
};
} // namespace

std::vector<GlyphRun> glyph_runs(std::string_view text, Rect bounds, Rect clip) {
    const auto wide = utf16(text);
    thread_local const DirectWrite dwrite;
    ComPtr<IDWriteTextLayout> layout;
    require(dwrite.factory->CreateTextLayout(wide.data(), static_cast<UINT32>(wide.size()), dwrite.format.Get(),
        static_cast<float>(bounds.width), static_cast<float>(bounds.height), &layout), "Shape UI text");
    Rasterizer renderer(*dwrite.factory.Get(), clip);
    const HRESULT result = layout->Draw(nullptr, &renderer, static_cast<float>(bounds.x), static_cast<float>(bounds.y));
    if (renderer.error) std::rethrow_exception(renderer.error);
    require(result, "Draw DirectWrite layout");
    return std::move(renderer.runs);
}

} // namespace graphics_ui::sdk_study
