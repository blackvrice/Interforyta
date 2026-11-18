#include "directwrite.hpp"
#include <windows.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <cmath>
#include <stdexcept>

namespace graphics_ui::flex_layout {
namespace {
using Microsoft::WRL::ComPtr;

void check(HRESULT result, const char* operation) {
    if (FAILED(result)) throw std::runtime_error(std::string(operation) + " failed (" + std::to_string(result) + ")");
}
std::wstring utf16(std::string_view input) {
    if (input.empty()) return {};
    const int size = static_cast<int>(input.size());
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(), size, nullptr, 0);
    if (!count) throw std::invalid_argument("Invalid UTF-8 for DirectWrite");
    std::wstring output(count, L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(), size, output.data(), count) != count)
        throw std::runtime_error("DirectWrite UTF-16 conversion failed");
    return output;
}

class DirectWrite final : public Fonts {
    ComPtr<IDWriteFactory> factory_;
    ComPtr<IDWriteFontCollection> collection_;
public:
    DirectWrite() {
        check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory),
                                  reinterpret_cast<IUnknown**>(factory_.GetAddressOf())), "DWriteCreateFactory");
        check(factory_->GetSystemFontCollection(collection_.GetAddressOf(), TRUE), "GetSystemFontCollection");
    }
    TextMetrics measure(std::string_view text, std::string_view family, int size, int width, bool wrap) const override {
        const auto source = utf16(text);
        const auto name = utf16(family);
        UINT32 index{};
        BOOL exists{};
        check(collection_->FindFamilyName(name.c_str(), &index, &exists), "FindFamilyName");
        if (!exists) throw std::invalid_argument("DirectWrite font family unavailable: " + std::string(family));
        ComPtr<IDWriteTextFormat> format;
        check(factory_->CreateTextFormat(name.c_str(), collection_.Get(), DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, static_cast<float>(size), L"ko-KR", format.GetAddressOf()), "CreateTextFormat");
        check(format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP), "SetWordWrapping");
        ComPtr<IDWriteTextLayout> layout;
        check(factory_->CreateTextLayout(source.c_str(), static_cast<UINT32>(source.size()), format.Get(), static_cast<float>(width),
            static_cast<float>(limit), layout.GetAddressOf()), "CreateTextLayout");
        DWRITE_TEXT_METRICS metrics{};
        check(layout->GetMetrics(&metrics), "GetMetrics");
        FLOAT min_width{};
        if (!wrap) {
            // DetermineMinWidth follows the wrapping policy of the text layout.
            check(layout->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP), "SetWordWrapping for min-content");
            check(layout->DetermineMinWidth(&min_width), "DetermineMinWidth");
            check(layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP), "Restore no-wrap");
        } else {
            check(layout->DetermineMinWidth(&min_width), "DetermineMinWidth");
        }
        std::vector<DWRITE_LINE_METRICS> lines(metrics.lineCount);
        UINT32 actual{};
        if (!lines.empty()) check(layout->GetLineMetrics(lines.data(), metrics.lineCount, &actual), "GetLineMetrics");
        auto dip = [](float value) { return static_cast<int>(std::ceil(value)); };
        return {dip(metrics.widthIncludingTrailingWhitespace), dip(metrics.height), actual ? dip(lines.front().baseline) : 0,
                dip(min_width), static_cast<int>(metrics.lineCount)};
    }
};
} // namespace

std::shared_ptr<const Fonts> directwrite_fonts() { return std::make_shared<DirectWrite>(); }
} // namespace graphics_ui::flex_layout
