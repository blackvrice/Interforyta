#pragma once

#include "../headless/settings.hpp"

#include <graphics-ui/core/text.hpp>

#include <windows.h>
#include <dwrite.h>
#include <wrl/client.h>

#undef DrawText

namespace graphics_ui::example::win32 {

inline Result<std::string> clipboardUtf8(std::wstring_view wide) {
    if (wide.empty()) return std::string{};
    if (wide.size() > name_max_bytes) return std::unexpected(ErrorCode::limit_exceeded);
    const auto units = static_cast<int>(wide.size());
    const auto bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), units, nullptr, 0, nullptr, nullptr);
    if (bytes == 0) return std::unexpected(ErrorCode::invalid_argument);
    if (static_cast<std::size_t>(bytes) > name_max_bytes) return std::unexpected(ErrorCode::limit_exceeded);
    std::string utf8(bytes, '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), units, utf8.data(), bytes, nullptr, nullptr) != bytes)
        return std::unexpected(ErrorCode::invalid_argument);
    return utf8;
}

inline Result<std::wstring> nameUtf16(std::string_view utf8) {
    if (utf8.empty()) return std::wstring{};
    if (utf8.size() > name_max_bytes + name_prefix.size()) return std::unexpected(ErrorCode::limit_exceeded);
    const auto bytes = static_cast<int>(utf8.size());
    const auto units = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), bytes, nullptr, 0);
    if (units == 0) return std::unexpected(ErrorCode::invalid_argument);
    std::wstring wide(units, L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), bytes, wide.data(), units) != units)
        return std::unexpected(ErrorCode::invalid_argument);
    return wide;
}

class ClipboardLease {
public:
    explicit ClipboardLease(HWND window) noexcept : open_(OpenClipboard(window) != FALSE) {}
    ClipboardLease(const ClipboardLease&) = delete;
    ClipboardLease& operator=(const ClipboardLease&) = delete;
    ~ClipboardLease() { if (open_) CloseClipboard(); }
    explicit operator bool() const noexcept { return open_; }
private:
    bool open_;
};

inline Result<std::string> readNameText(HGLOBAL data) {
    if (!data) return std::unexpected(ErrorCode::evaluation_failed);
    const auto units = GlobalSize(data) / sizeof(wchar_t);
    const auto* start = static_cast<const wchar_t*>(GlobalLock(data));
    if (!start) return std::unexpected(ErrorCode::evaluation_failed);
    struct Unlock { HGLOBAL data; ~Unlock() { GlobalUnlock(data); } } unlock{data};
    const auto stop = start + std::min(units, name_max_bytes + 1);
    const auto end = std::find(start, stop, L'\0');
    if (end == stop) return std::unexpected(units > name_max_bytes ? ErrorCode::limit_exceeded : ErrorCode::invalid_argument);
    return clipboardUtf8(std::wstring_view(start, end));
}

inline Result<std::string> readClipboard(HWND window) {
    const ClipboardLease clipboard(window);
    if (!clipboard) return std::unexpected(ErrorCode::busy);
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return std::string{};
    return readNameText(GetClipboardData(CF_UNICODETEXT));
}

inline Result<void> writeClipboard(HWND window, std::string_view value) {
    auto wide = nameUtf16(value);
    if (!wide) return std::unexpected(wide.error());
    struct ClipboardPayload {
        HGLOBAL memory;
        ~ClipboardPayload() { if (memory) GlobalFree(memory); }
    } payload{GlobalAlloc(GMEM_MOVEABLE, (wide->size() + 1) * sizeof(wchar_t))};
    if (!payload.memory) return std::unexpected(ErrorCode::out_of_memory);
    const auto storage = static_cast<wchar_t*>(GlobalLock(payload.memory));
    if (!storage) return std::unexpected(ErrorCode::evaluation_failed);
    std::copy_n(wide->c_str(), wide->size() + 1, storage);
    GlobalUnlock(payload.memory);
    const ClipboardLease clipboard(window);
    if (!clipboard) return std::unexpected(ErrorCode::busy);
    if (!EmptyClipboard() || !SetClipboardData(CF_UNICODETEXT, payload.memory))
        return std::unexpected(ErrorCode::evaluation_failed);
    payload.memory = nullptr; // Windows owns the block after publication.
    return {};
}

class NameHitTester {
public:
    NameHitTester() {
        require(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(factory_.GetAddressOf()))), "Create Settings text layout factory");
    }

    [[nodiscard]] std::size_t offsetAt(const DrawText& draw, LayoutPoint point, double dpi) const {
        const auto text = layout(draw, dpi);
        BOOL trailing{}, inside{};
        DWRITE_HIT_TEST_METRICS hit{};
        require(SUCCEEDED(text.layout->HitTestPoint(float((point.x - draw.bounds.x) * dpi),
            float((point.y - draw.bounds.y) * dpi), &trailing, &inside, &hit)), "Hit-test Settings name");
        const auto unit = hit.textPosition + (trailing ? hit.length : 0);
        const auto right = std::ranges::lower_bound(text.boundaries, unit, {}, &Boundary::utf16);
        if (right == text.boundaries.begin()) return right->byte;
        if (right == text.boundaries.end()) return text.boundaries.back().byte;
        const auto& left = *std::prev(right);
        const auto before = unit - left.utf16, after = right->utf16 - unit;
        return before < after || (before == after && !trailing) ? left.byte : right->byte;
    }

    [[nodiscard]] NameDecoration decoration(const DrawText& draw, TextSelection selection, double dpi) const {
        const auto text = layout(draw, dpi);
        const auto position = [&](std::size_t byte) {
            const auto found = std::ranges::lower_bound(text.boundaries, byte, {}, &Boundary::byte);
            require(found != text.boundaries.end() && found->byte == byte, "Settings selection left a grapheme boundary");
            return found->utf16;
        };
        const auto anchor = position(selection.anchor), caret = position(selection.caret);
        NameDecoration result;
        if (anchor != caret) {
            const auto [first, past] = std::minmax(anchor, caret);
            std::vector<DWRITE_HIT_TEST_METRICS> regions(past - first);
            UINT32 count{};
            auto status = text.layout->HitTestTextRange(first, past - first, 0, 0, regions.data(),
                static_cast<UINT32>(regions.size()), &count);
            if (status == HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)) {
                regions.resize(count);
                status = text.layout->HitTestTextRange(first, past - first, 0, 0, regions.data(),
                    static_cast<UINT32>(regions.size()), &count);
            }
            require(SUCCEEDED(status) && count <= regions.size(), "Resolve Settings selection rectangles");
            for (UINT32 index = 0; index < count; ++index) {
                const auto& rect = regions[index];
                result.selection.push_back({{draw.bounds.x + rect.left / dpi, draw.bounds.y + rect.top / dpi,
                    rect.width / dpi, rect.height / dpi}, {50, 130, 216, 140}});
            }
        }
        float x{}, y{};
        DWRITE_HIT_TEST_METRICS metric{};
        const auto trailing = caret == text.boundaries.back().utf16;
        require(SUCCEEDED(text.layout->HitTestTextPosition(trailing ? caret - 1 : caret, trailing, &x, &y, &metric)),
                "Resolve Settings caret rectangle");
        result.caret = {{draw.bounds.x + x / dpi, draw.bounds.y + y / dpi, 2 / dpi, metric.height / dpi}, draw.color};
        return result;
    }

private:
    struct Boundary { std::size_t byte; UINT32 utf16; };
    struct Layout {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        std::vector<Boundary> boundaries;
    };

    [[nodiscard]] Layout layout(const DrawText& draw, double dpi) const {
        require(draw.utf8.starts_with(name_prefix) && dpi > 0, "Invalid Settings name label");
        const auto utf8 = std::string_view(draw.utf8).substr(name_prefix.size());
        const auto wide = checked(nameUtf16(draw.utf8), "convert Settings name layout");
        const auto edges = checked(textBoundaries(utf8), "analyze Settings name");
        Layout result;
        auto scalar = edges.scalars.begin();
        auto units = static_cast<UINT32>(name_prefix.size());
        for (const auto byte : edges.graphemes) {
            while (*scalar < byte) {
                units += *(scalar + 1) - *scalar == 4 ? 2 : 1;
                ++scalar;
            }
            result.boundaries.push_back({byte, units});
        }
        Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
        require(SUCCEEDED(factory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, float(draw.em_size * dpi), L"en-US", &format)) &&
            SUCCEEDED(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP)), "Configure Settings name layout");
        require(SUCCEEDED(factory_->CreateTextLayout(wide.data(), units, format.Get(), float(draw.bounds.width * dpi),
            float(draw.bounds.height * dpi), &result.layout)), "Create Settings name layout");
        return result;
    }

    Microsoft::WRL::ComPtr<IDWriteFactory> factory_;
};

} // namespace graphics_ui::example::win32
