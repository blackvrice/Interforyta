#pragma once

#include "settings_text.hpp"

#include <imm.h>

#include <cmath>

namespace graphics_ui::example::win32 {

struct ImeUpdate {
    std::optional<std::wstring> result, preedit;
    std::optional<std::size_t> cursor;
};

class ImmContext {
public:
    explicit ImmContext(HWND window) noexcept : window_(window), context_(ImmGetContext(window)) {}
    ImmContext(const ImmContext&) = delete;
    ImmContext& operator=(const ImmContext&) = delete;
    ~ImmContext() { if (context_) ImmReleaseContext(window_, context_); }
    HIMC get() const noexcept { return context_; }
private:
    HWND window_;
    HIMC context_;
};

inline Result<std::optional<std::wstring>> readImeString(HIMC context, DWORD field) {
    const auto bytes = ImmGetCompositionStringW(context, field, nullptr, 0);
    if (bytes == IMM_ERROR_NODATA) return std::nullopt;
    if (bytes < 0 || bytes % sizeof(wchar_t) != 0) return std::unexpected(ErrorCode::evaluation_failed);
    const auto count = static_cast<std::size_t>(bytes) / sizeof(wchar_t);
    if (count > name_max_bytes) return std::unexpected(ErrorCode::limit_exceeded);
    std::wstring value(count, L'\0');
    if (bytes != 0 && ImmGetCompositionStringW(context, field, value.data(), static_cast<DWORD>(bytes)) != bytes)
        return std::unexpected(ErrorCode::evaluation_failed);
    return std::optional{std::move(value)};
}

inline Result<ImeUpdate> readIme(HWND window, WPARAM character, LPARAM flags) {
    const ImmContext context(window);
    if (!context.get()) return std::unexpected(ErrorCode::stale_handle);
    ImeUpdate update;
    if (flags & GCS_RESULTSTR) {
        auto value = readImeString(context.get(), GCS_RESULTSTR);
        if (!value) return std::unexpected(value.error());
        update.result = std::move(*value);
    }
    if (flags & GCS_COMPSTR) {
        auto value = readImeString(context.get(), GCS_COMPSTR);
        if (!value) return std::unexpected(value.error());
        update.preedit = std::move(*value);
    } else if (flags & CS_INSERTCHAR) {
        update.preedit = std::wstring(1, static_cast<wchar_t>(character));
        update.cursor = flags & CS_NOMOVECARET ? 0 : 1;
    }
    if (flags & GCS_CURSORPOS) {
        const auto cursor = ImmGetCompositionStringW(context.get(), GCS_CURSORPOS, nullptr, 0);
        if (cursor >= 0) update.cursor = static_cast<std::size_t>(cursor);
        else if (cursor != IMM_ERROR_NODATA) return std::unexpected(ErrorCode::evaluation_failed);
    }
    return update;
}

inline std::optional<RECT> candidateArea(LayoutRect caret, double dpi, RECT client) noexcept {
    if (!std::isfinite(dpi) || dpi <= 0 || client.right <= client.left || client.bottom <= client.top ||
        !std::isfinite(caret.x) || !std::isfinite(caret.y) || !std::isfinite(caret.width) || !std::isfinite(caret.height) ||
        !(caret.width > 0) || !(caret.height > 0)) return {};
    const auto edge = [](double pixel, LONG low, LONG high) {
        return static_cast<LONG>(std::clamp(pixel, double(low), double(high)));
    };
    const auto left = edge(std::floor(caret.x * dpi), client.left, client.right - 1);
    const auto top = edge(std::floor(caret.y * dpi), client.top, client.bottom - 1);
    const auto right = edge(std::ceil((caret.x + caret.width) * dpi), left + 1, client.right);
    const auto bottom = edge(std::ceil((caret.y + caret.height) * dpi), top + 1, client.bottom);
    return RECT{left, top, right, bottom};
}

inline void placeIme(HWND window, RECT caret, std::uint32_t candidates) noexcept {
    const ImmContext context(window);
    if (!context.get()) return;
    COMPOSITIONFORM composition{CFS_POINT, {caret.left, caret.top}, {}};
    ImmSetCompositionWindow(context.get(), &composition);
    for (DWORD index = 0; index < 32; ++index) {
        if ((candidates & (std::uint32_t{1} << index)) == 0) continue;
        CANDIDATEFORM candidate{index, CFS_EXCLUDE, {caret.left, caret.bottom}, caret};
        ImmSetCandidateWindow(context.get(), &candidate);
    }
}

inline void cancelIme(HWND window) noexcept {
    const ImmContext context(window);
    if (context.get()) ImmNotifyIME(context.get(), NI_COMPOSITIONSTR, CPS_CANCEL, 0);
}

class NameIme {
public:
    void start(Settings& settings) {
        end();
        session_ = checked(settings.beginNameInput(), "read IME focus session");
        if (!session_) return;
        base_ = settings.name();
        replaced_ = settings.nameSelection();
    }

    void end() noexcept {
        session_.reset();
        clearPreedit();
        base_.clear();
    }

    bool synchronize(Settings& settings) {
        if (session_ && (checked(settings.beginNameInput(), "verify IME focus session") != session_ ||
                settings.nameSelection() != replaced_ || settings.name() != base_)) {
            end();
            return true;
        }
        return false;
    }

    [[nodiscard]] Result<bool> update(Settings& settings, ImeUpdate update) {
        if (synchronize(settings) || !session_) return std::unexpected(ErrorCode::stale_handle);
        bool changed{};
        if (update.result) {
            auto value = clipboardUtf8(*update.result);
            if (!value) return std::unexpected(value.error());
            if (!value->empty()) {
                const auto result = settings.editName(*session_, {TextEditAction::replace_selection, *value});
                if (!result) {
                    clearPreedit();
                    return std::unexpected(result.error());
                }
                changed = *result;
                base_ = settings.name();
                replaced_ = settings.nameSelection();
            }
            changed |= preview_.has_value();
            clearPreedit();
        }
        if (!update.preedit && !update.cursor) return changed;
        const auto& wide = update.preedit ? *update.preedit : preedit_;
        auto cursor = update.cursor.value_or(update.preedit ? wide.size() : cursor_);
        if (cursor > wide.size()) return std::unexpected(ErrorCode::invalid_argument);
        if (cursor > 0 && cursor < wide.size() && wide[cursor] >= 0xdc00 && wide[cursor] <= 0xdfff) --cursor;
        auto text = clipboardUtf8(wide);
        if (!text) return std::unexpected(text.error());
        if (text->empty()) {
            changed |= preview_.has_value();
            clearPreedit();
            return changed;
        }
        const auto prefix = clipboardUtf8(std::wstring_view(wide).substr(0, cursor));
        if (!prefix) return std::unexpected(prefix.error());
        const auto [first, past] = std::minmax(replaced_.anchor, replaced_.caret);
        auto projected = base_;
        projected.replace(first, past - first, *text);
        auto valid = settings.validateNamePreview(*session_, projected);
        if (!valid) return std::unexpected(valid.error());
        const auto edges = checked(textBoundaries(*valid), "analyze IME preview");
        const auto& graphemes = edges.graphemes;
        const auto start = *std::prev(std::ranges::upper_bound(graphemes, first));
        const auto stop = *std::ranges::lower_bound(graphemes, first + text->size());
        const auto caret = *std::ranges::lower_bound(graphemes, first + prefix->size());
        if (update.preedit) preedit_ = std::move(*update.preedit);
        cursor_ = cursor;
        preview_ = NameComposition{std::move(*valid), {caret, caret}, {start, stop}};
        return true;
    }

    bool active() const noexcept { return session_.has_value(); }
    const NameComposition* preview() const & noexcept { return preview_ ? &*preview_ : nullptr; }
    const NameComposition* preview() const && = delete;

private:
    void clearPreedit() noexcept { preedit_.clear(); preview_.reset(); cursor_ = 0; }

    std::optional<TextInput::EditSession> session_;
    TextSelection replaced_;
    std::string base_;
    std::wstring preedit_;
    std::size_t cursor_{};
    std::optional<NameComposition> preview_;
};

} // namespace graphics_ui::example::win32
