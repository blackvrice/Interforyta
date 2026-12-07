#include <graphics-ui/platform/win32_native_services.hpp>

#if defined(_WIN32)

#include <windows.h>
#include <commdlg.h>
#include <dwrite_2.h>
#include <imm.h>
#include <knownfolders.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <string>
#include <unordered_set>
#include <vector>

namespace graphics_ui::platform {
namespace {

using Microsoft::WRL::ComPtr;

struct ScopedComInit {
    HRESULT hr{E_FAIL};
    bool should_uninit{false};

    ScopedComInit() noexcept {
        hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        if (SUCCEEDED(hr)) {
            should_uninit = true;
        } else if (hr == RPC_E_CHANGED_MODE) {
            // 이미 MTA로 초기화된 스레드에서는 현재 COM 아파트먼트를 그대로 사용한다.
            hr = S_OK;
            should_uninit = false;
        }
    }

    ~ScopedComInit() noexcept {
        if (should_uninit) {
            CoUninitialize();
        }
    }
};

core::Result<std::wstring> utf8ToWide(std::string_view utf8) {
    if (utf8.empty()) {
        return std::wstring{};
    }
    const int needed = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    if (MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), out.data(), needed) <= 0) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }
    return std::move(out);
}

core::Result<std::string> wideToUtf8(std::wstring_view wide) {
    if (wide.empty()) {
        return std::string{};
    }
    const int needed = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }
    std::string out(static_cast<std::size_t>(needed), '\0');
    if (WideCharToMultiByte(
            CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()),
            out.data(), needed, nullptr, nullptr) <= 0) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }
    return std::move(out);
}

core::Result<void> configureComDialog(
    IFileDialog* dialog,
    const core::NativeFileDialogSpec& spec,
    std::uint32_t& out_filter_count) {
    DWORD options = 0;
    if (FAILED(dialog->GetOptions(&options))) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    options |= FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR;
    if (spec.require_existing_path) {
        options |= FOS_PATHMUSTEXIST;
    }
    if (spec.kind == core::FileDialogKind::open_file || spec.kind == core::FileDialogKind::open_multiple_files) {
        options |= FOS_FILEMUSTEXIST;
    }
    if (spec.kind == core::FileDialogKind::open_multiple_files) {
        options |= FOS_ALLOWMULTISELECT;
    }
    if (spec.kind == core::FileDialogKind::select_folder) {
        options |= FOS_PICKFOLDERS;
    }
    if (spec.kind == core::FileDialogKind::save_file && spec.confirm_overwrite) {
        options |= FOS_OVERWRITEPROMPT;
    }
    if (FAILED(dialog->SetOptions(options))) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    if (!spec.title.empty()) {
        auto wtitle = utf8ToWide(spec.title);
        if (!wtitle) return std::unexpected(wtitle.error());
        if (FAILED(dialog->SetTitle(wtitle.value().c_str()))) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
    }
    if (!spec.default_file_name.empty()) {
        auto wname = utf8ToWide(spec.default_file_name);
        if (!wname) return std::unexpected(wname.error());
        if (FAILED(dialog->SetFileName(wname.value().c_str()))) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
    }
    if (!spec.default_extension.empty()) {
        auto wext = utf8ToWide(spec.default_extension);
        if (!wext) return std::unexpected(wext.error());
        if (FAILED(dialog->SetDefaultExtension(wext.value().c_str()))) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
    }
    if (!spec.initial_directory.empty()) {
        auto wdir = utf8ToWide(spec.initial_directory);
        if (!wdir) return std::unexpected(wdir.error());
        ComPtr<IShellItem> folder_item;
        if (SUCCEEDED(SHCreateItemFromParsingName(wdir.value().c_str(), nullptr, IID_PPV_ARGS(&folder_item)))) {
            (void)dialog->SetFolder(folder_item.Get());
        }
    }

    out_filter_count = 0;
    if (!spec.filters.empty()) {
        std::vector<std::wstring> labels;
        std::vector<std::wstring> specs_joined;
        labels.reserve(spec.filters.size());
        specs_joined.reserve(spec.filters.size());
        for (const auto& f : spec.filters) {
            auto wl = utf8ToWide(f.label);
            if (!wl) return std::unexpected(wl.error());
            std::string joined;
            for (std::size_t i = 0; i < f.patterns.size(); ++i) {
                if (i > 0) joined.push_back(';');
                joined.append(f.patterns[i]);
            }
            auto ws = utf8ToWide(joined);
            if (!ws) return std::unexpected(ws.error());
            labels.push_back(std::move(wl.value()));
            specs_joined.push_back(std::move(ws.value()));
        }
        std::vector<COMDLG_FILTERSPEC> native_specs;
        native_specs.reserve(spec.filters.size());
        for (std::size_t i = 0; i < spec.filters.size(); ++i) {
            native_specs.push_back(COMDLG_FILTERSPEC{labels[i].c_str(), specs_joined[i].c_str()});
        }
        if (FAILED(dialog->SetFileTypes(static_cast<UINT>(native_specs.size()), native_specs.data()))) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        if (FAILED(dialog->SetFileTypeIndex(static_cast<UINT>(spec.default_filter_index + 1)))) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        out_filter_count = static_cast<std::uint32_t>(native_specs.size());
    }
    return {};
}

class Win32FileDialogHostImpl final : public core::NativeFileDialogHost {
public:
    core::Result<core::NativeFileDialogResult> showDialog(const core::NativeFileDialogSpec& spec) override {
        auto valid = core::validateFileDialogSpec(spec);
        if (!valid) {
            return std::unexpected(valid.error());
        }
        ScopedComInit com;
        if (FAILED(com.hr)) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }

        ComPtr<IFileDialog> dialog;
        const bool is_save = (spec.kind == core::FileDialogKind::save_file);
        const HRESULT create_hr = CoCreateInstance(
            is_save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog,
            nullptr,
            CLSCTX_INPROC_SERVER,
            is_save ? IID_IFileSaveDialog : IID_IFileOpenDialog,
            reinterpret_cast<void**>(dialog.GetAddressOf()));
        if (FAILED(create_hr) || !dialog) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }

        std::uint32_t filter_count = 0;
        auto cfg = configureComDialog(dialog.Get(), spec, filter_count);
        if (!cfg) {
            return std::unexpected(cfg.error());
        }

        HWND owner = reinterpret_cast<HWND>(static_cast<std::uintptr_t>(spec.owner_window_token));
        const HRESULT show_hr = dialog->Show(owner);
        if (show_hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
            core::NativeFileDialogResult cancelled{};
            cancelled.status = core::NativeFileDialogStatus::cancelled;
            return std::move(cancelled);
        }
        if (FAILED(show_hr)) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }

        core::NativeFileDialogResult result{};
        result.status = core::NativeFileDialogStatus::selected;
        UINT chosen_filter = 1;
        if (SUCCEEDED(dialog->GetFileTypeIndex(&chosen_filter)) && chosen_filter >= 1) {
            result.selected_filter_index = static_cast<std::size_t>(chosen_filter - 1);
        }

        if (spec.kind == core::FileDialogKind::open_multiple_files) {
            ComPtr<IFileOpenDialog> open_dlg;
            if (FAILED(dialog.As(&open_dlg))) {
                return std::unexpected(core::ErrorCode::evaluation_failed);
            }
            ComPtr<IShellItemArray> items;
            if (FAILED(open_dlg->GetResults(&items)) || !items) {
                return std::unexpected(core::ErrorCode::evaluation_failed);
            }
            DWORD count = 0;
            if (FAILED(items->GetCount(&count))) {
                return std::unexpected(core::ErrorCode::evaluation_failed);
            }
            for (DWORD i = 0; i < count; ++i) {
                ComPtr<IShellItem> item;
                if (FAILED(items->GetItemAt(i, &item)) || !item) continue;
                PWSTR raw_path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw_path)) && raw_path) {
                    auto u8 = wideToUtf8(raw_path);
                    CoTaskMemFree(raw_path);
                    if (!u8) return std::unexpected(u8.error());
                    result.paths.push_back(std::move(u8.value()));
                }
            }
        } else {
            ComPtr<IShellItem> item;
            if (FAILED(dialog->GetResult(&item)) || !item) {
                return std::unexpected(core::ErrorCode::evaluation_failed);
            }
            PWSTR raw_path = nullptr;
            if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw_path)) || !raw_path) {
                return std::unexpected(core::ErrorCode::evaluation_failed);
            }
            auto u8 = wideToUtf8(raw_path);
            CoTaskMemFree(raw_path);
            if (!u8) return std::unexpected(u8.error());
            result.paths.push_back(std::move(u8.value()));
        }

        return std::move(result);
    }
};

} // namespace

std::shared_ptr<core::NativeFileDialogHost> createWin32FileDialogHost() {
    return std::make_shared<Win32FileDialogHostImpl>();
}

core::Result<Win32FileDialogProbeReport> probeWin32FileDialogConfiguration(const core::NativeFileDialogSpec& spec) {
    auto valid = core::validateFileDialogSpec(spec);
    if (!valid) {
        return std::unexpected(valid.error());
    }
    ScopedComInit com;
    if (FAILED(com.hr)) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    Win32FileDialogProbeReport report{};
    report.com_initialized = true;

    ComPtr<IFileDialog> dialog;
    const bool is_save = (spec.kind == core::FileDialogKind::save_file);
    const HRESULT create_hr = CoCreateInstance(
        is_save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog,
        nullptr,
        CLSCTX_INPROC_SERVER,
        is_save ? IID_IFileSaveDialog : IID_IFileOpenDialog,
        reinterpret_cast<void**>(dialog.GetAddressOf()));
    if (FAILED(create_hr) || !dialog) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    report.dialog_created = true;

    std::uint32_t filter_count = 0;
    auto cfg = configureComDialog(dialog.Get(), spec, filter_count);
    if (!cfg) {
        return std::unexpected(cfg.error());
    }
    report.options_applied = true;
    report.filters_applied = (spec.filters.empty() || filter_count == spec.filters.size());
    report.applied_filter_count = filter_count;
    return report;
}

core::Result<Win32ColorEmojiAnalysis> analyzeWin32ColorEmojiRun(
    std::string_view emoji_utf8,
    float em_size,
    std::string_view font_family) {
    if (emoji_utf8.empty() || em_size <= 0.0f) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }
    auto wfamily = utf8ToWide(font_family);
    if (!wfamily) {
        return std::unexpected(wfamily.error());
    }

    // 첫 번째 UTF-8 스칼라 코드포인트를 추출한다.
    std::vector<UINT32> codepoints;
    std::size_t i = 0;
    while (i < emoji_utf8.size()) {
        const auto b0 = static_cast<unsigned char>(emoji_utf8[i]);
        UINT32 cp = 0;
        if (b0 < 0x80u) {
            cp = b0;
            i += 1;
        } else if ((b0 & 0xE0u) == 0xC0u && i + 1 < emoji_utf8.size()) {
            cp = ((b0 & 0x1Fu) << 6) | (static_cast<unsigned char>(emoji_utf8[i + 1]) & 0x3Fu);
            i += 2;
        } else if ((b0 & 0xF0u) == 0xE0u && i + 2 < emoji_utf8.size()) {
            cp = ((b0 & 0x0Fu) << 12) | ((static_cast<unsigned char>(emoji_utf8[i + 1]) & 0x3Fu) << 6) |
                 (static_cast<unsigned char>(emoji_utf8[i + 2]) & 0x3Fu);
            i += 3;
        } else if ((b0 & 0xF8u) == 0xF0u && i + 3 < emoji_utf8.size()) {
            cp = ((b0 & 0x07u) << 18) | ((static_cast<unsigned char>(emoji_utf8[i + 1]) & 0x3Fu) << 12) |
                 ((static_cast<unsigned char>(emoji_utf8[i + 2]) & 0x3Fu) << 6) |
                 (static_cast<unsigned char>(emoji_utf8[i + 3]) & 0x3Fu);
            i += 4;
        } else {
            return std::unexpected(core::ErrorCode::invalid_argument);
        }
        if (cp != 0xFE0Fu) {
            codepoints.push_back(cp);
        }
    }
    if (codepoints.empty()) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }

    ComPtr<IDWriteFactory2> factory;
    if (FAILED(DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory2),
            reinterpret_cast<IUnknown**>(factory.GetAddressOf()))) || !factory) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    ComPtr<IDWriteFontCollection> collection;
    if (FAILED(factory->GetSystemFontCollection(&collection, FALSE)) || !collection) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    UINT32 family_index = 0;
    BOOL exists = FALSE;
    if (FAILED(collection->FindFamilyName(wfamily.value().c_str(), &family_index, &exists)) || !exists) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    ComPtr<IDWriteFontFamily> family;
    if (FAILED(collection->GetFontFamily(family_index, &family)) || !family) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    ComPtr<IDWriteFont> font;
    if (FAILED(family->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font)) || !font) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    ComPtr<IDWriteFontFace> face;
    if (FAILED(font->CreateFontFace(&face)) || !face) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    std::vector<UINT16> glyph_indices(codepoints.size(), 0);
    if (FAILED(face->GetGlyphIndices(codepoints.data(), static_cast<UINT32>(codepoints.size()), glyph_indices.data()))) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    DWRITE_GLYPH_RUN run{};
    run.fontFace = face.Get();
    run.fontEmSize = em_size;
    run.glyphCount = 1;
    run.glyphIndices = glyph_indices.data();
    FLOAT advance = em_size;
    run.glyphAdvances = &advance;
    DWRITE_GLYPH_OFFSET offset{0.0f, 0.0f};
    run.glyphOffsets = &offset;

    ComPtr<IDWriteColorGlyphRunEnumerator> color_enum;
    const HRESULT trans_hr = factory->TranslateColorGlyphRun(
        0.0f, 0.0f, &run, nullptr, DWRITE_MEASURING_MODE_NATURAL, nullptr, 0, &color_enum);

    Win32ColorEmojiAnalysis analysis{};
    analysis.font_family = std::string(font_family);
    if (trans_hr == DWRITE_E_NOCOLOR) {
        analysis.color_layers_supported = false;
        return std::move(analysis);
    }
    if (FAILED(trans_hr) || !color_enum) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    analysis.color_layers_supported = true;
    BOOL has_run = FALSE;
    while (SUCCEEDED(color_enum->MoveNext(&has_run)) && has_run) {
        const DWRITE_COLOR_GLYPH_RUN* layer_run = nullptr;
        if (FAILED(color_enum->GetCurrentRun(&layer_run)) || !layer_run) {
            break;
        }
        Win32ColorGlyphLayer layer{};
        if (layer_run->glyphRun.glyphCount > 0 && layer_run->glyphRun.glyphIndices) {
            layer.glyph_index = layer_run->glyphRun.glyphIndices[0];
        }
        auto toByte = [](float v) noexcept -> std::uint8_t {
            const float clamped = std::clamp(v, 0.0f, 1.0f);
            return static_cast<std::uint8_t>(std::lround(clamped * 255.0f));
        };
        layer.red = toByte(layer_run->runColor.r);
        layer.green = toByte(layer_run->runColor.g);
        layer.blue = toByte(layer_run->runColor.b);
        layer.alpha = toByte(layer_run->runColor.a);
        analysis.layers.push_back(layer);
    }
    analysis.layer_count = static_cast<std::uint32_t>(analysis.layers.size());
    return std::move(analysis);
}

namespace {

HWND createHiddenMessageWindow(const wchar_t* title) noexcept {
    // 전경 창을 띄우지 않는 격리 Message-Only 창이다.
    return CreateWindowExW(
        0, L"STATIC", title ? title : L"GraphicsUIHiddenMsg",
        0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
}

UINT mapKeyModifiersToWin32(core::KeyModifiers mods) noexcept {
    const unsigned m = static_cast<unsigned>(mods);
    UINT out = MOD_NOREPEAT;
    if (m & static_cast<unsigned>(core::KeyModifiers::alt)) out |= MOD_ALT;
    if (m & static_cast<unsigned>(core::KeyModifiers::control)) out |= MOD_CONTROL;
    if (m & static_cast<unsigned>(core::KeyModifiers::shift)) out |= MOD_SHIFT;
    if (m & static_cast<unsigned>(core::KeyModifiers::meta)) out |= MOD_WIN;
    return out;
}

class Win32PlatformIntegrationBackendImpl final : public core::PlatformIntegrationBackend {
public:
    ~Win32PlatformIntegrationBackendImpl() noexcept override {
        if (hotkey_hwnd_) {
            for (const std::uint32_t id : registered_hotkeys_) {
                UnregisterHotKey(hotkey_hwnd_, static_cast<int>(id));
            }
            DestroyWindow(hotkey_hwnd_);
            hotkey_hwnd_ = nullptr;
        }
    }

    core::PlatformCapabilities capabilities() const noexcept override {
        const bool has_shell_tray = isWin32ShellTrayAvailable();
        core::PlatformCapabilities c{};
        c.clipboard = true;
        c.os_file_drag_drop = true;
        c.system_tray = has_shell_tray;
        c.system_notification = has_shell_tray;
        c.native_menu = true;
        c.global_hotkey = true;
        c.file_association = true;
        c.uri_scheme = true;
        c.open_url = true;
        c.open_file = true;
        c.reveal_in_file_manager = true;
        c.standard_paths = true;
        c.system_theme_detection = true;
        c.system_locale_detection = true;
        c.system_font_detection = true;
        return c;
    }

    core::Result<std::string> standardPath(core::StandardPathKind kind) const override {
        if (kind == core::StandardPathKind::temp) {
            wchar_t buf[MAX_PATH + 2]{};
            const DWORD len = GetTempPathW(static_cast<DWORD>(MAX_PATH + 1), buf);
            if (len == 0) return std::unexpected(core::ErrorCode::evaluation_failed);
            return wideToUtf8(std::wstring_view(buf, len));
        }
        KNOWNFOLDERID fid = FOLDERID_Profile;
        switch (kind) {
        case core::StandardPathKind::home: fid = FOLDERID_Profile; break;
        case core::StandardPathKind::config:
        case core::StandardPathKind::cache: fid = FOLDERID_LocalAppData; break;
        case core::StandardPathKind::documents: fid = FOLDERID_Documents; break;
        case core::StandardPathKind::downloads: fid = FOLDERID_Downloads; break;
        default: break;
        }
        PWSTR raw = nullptr;
        if (FAILED(SHGetKnownFolderPath(fid, 0, nullptr, &raw)) || !raw) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        auto u8 = wideToUtf8(raw);
        CoTaskMemFree(raw);
        return u8;
    }

    core::Result<core::SystemThemeSnapshot> detectSystemTheme() const override {
        core::SystemThemeSnapshot snap{};
        snap.os = core::HostOsKind::windows;
        snap.dpi_scale = 1.0;

        // AppsUseLightTheme == 0 -> Dark Mode.
        DWORD light_val = 1;
        DWORD size = sizeof(light_val);
        if (RegGetValueW(
                HKEY_CURRENT_USER,
                L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                L"AppsUseLightTheme",
                RRF_RT_REG_DWORD, nullptr, &light_val, &size) == ERROR_SUCCESS) {
            snap.prefer_dark = (light_val == 0);
        }

        // AccentColor (ABGR DWORD).
        DWORD accent_abgr = 0;
        DWORD accent_size = sizeof(accent_abgr);
        if (RegGetValueW(
                HKEY_CURRENT_USER,
                L"Software\\Microsoft\\Windows\\DWM",
                L"AccentColor",
                RRF_RT_REG_DWORD, nullptr, &accent_abgr, &accent_size) == ERROR_SUCCESS) {
            snap.system_accent = core::RenderColor{
                static_cast<std::uint8_t>(accent_abgr & 0xFFu),
                static_cast<std::uint8_t>((accent_abgr >> 8) & 0xFFu),
                static_cast<std::uint8_t>((accent_abgr >> 16) & 0xFFu),
                255u,
            };
        }

        HIGHCONTRASTW hc{};
        hc.cbSize = sizeof(hc);
        if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0)) {
            snap.high_contrast = (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
        }

        BOOL anim_enabled = TRUE;
        if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &anim_enabled, 0)) {
            snap.reduced_motion = (anim_enabled == FALSE);
        }
        return snap;
    }

    core::Result<std::string> detectSystemLocale() const override {
        wchar_t buf[LOCALE_NAME_MAX_LENGTH]{};
        const int len = GetUserDefaultLocaleName(buf, LOCALE_NAME_MAX_LENGTH);
        if (len <= 1) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        return wideToUtf8(std::wstring_view(buf, static_cast<std::size_t>(len - 1)));
    }

    core::Result<std::vector<std::string>> enumerateSystemFonts() const override {
        ComPtr<IDWriteFactory> factory;
        if (FAILED(DWriteCreateFactory(
                DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(factory.GetAddressOf()))) || !factory) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        ComPtr<IDWriteFontCollection> col;
        if (FAILED(factory->GetSystemFontCollection(&col, FALSE)) || !col) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        const UINT32 count = col->GetFontFamilyCount();
        std::vector<std::string> out;
        out.reserve(count);
        for (UINT32 i = 0; i < count; ++i) {
            ComPtr<IDWriteFontFamily> fam;
            ComPtr<IDWriteLocalizedStrings> names;
            if (FAILED(col->GetFontFamily(i, &fam)) || !fam) continue;
            if (FAILED(fam->GetFamilyNames(&names)) || !names) continue;
            UINT32 idx = 0;
            BOOL exists = FALSE;
            if (FAILED(names->FindLocaleName(L"en-us", &idx, &exists)) || !exists) idx = 0;
            UINT32 len = 0;
            if (FAILED(names->GetStringLength(idx, &len)) || len == 0) continue;
            std::wstring wname(static_cast<std::size_t>(len) + 1, L'\0');
            if (FAILED(names->GetString(idx, wname.data(), len + 1))) continue;
            wname.resize(len);
            auto u8 = wideToUtf8(wname);
            if (u8) out.push_back(std::move(u8.value()));
        }
        return out;
    }

    core::Result<void> openUrl(std::string_view url) override {
        auto wurl = utf8ToWide(url);
        if (!wurl) return std::unexpected(wurl.error());
        const auto res = reinterpret_cast<std::intptr_t>(
            ShellExecuteW(nullptr, L"open", wurl.value().c_str(), nullptr, nullptr, SW_SHOWNORMAL));
        return (res > 32) ? core::Result<void>{} : std::unexpected(core::ErrorCode::evaluation_failed);
    }

    core::Result<void> openFile(std::string_view path) override {
        return openUrl(path);
    }

    core::Result<void> revealInFileManager(std::string_view path) override {
        auto wpath = utf8ToWide(path);
        if (!wpath) return std::unexpected(wpath.error());
        const std::wstring arg = L"/select,\"" + wpath.value() + L"\"";
        const auto res = reinterpret_cast<std::intptr_t>(
            ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL));
        return (res > 32) ? core::Result<void>{} : std::unexpected(core::ErrorCode::evaluation_failed);
    }

    core::Result<void> showNotification(const core::SystemNotificationSpec& spec) override {
        if (spec.title.empty() && spec.body.empty()) {
            return std::unexpected(core::ErrorCode::invalid_argument);
        }
        auto tray = Win32SystemTrayIcon::create(0x47554910u, spec.title.empty() ? "GraphicsUI" : spec.title);
        if (!tray) {
            return std::unexpected(tray.error());
        }
        return (*tray)->showBalloon(spec);
    }

    core::Result<void> registerGlobalHotkey(std::uint32_t id, core::KeyChord chord) override {
        if (id == 0 || id > 0xBFFFu || chord.key == 0) {
            return std::unexpected(core::ErrorCode::invalid_argument);
        }
        if (registered_hotkeys_.contains(id)) {
            return std::unexpected(core::ErrorCode::invalid_argument);
        }
        if (!hotkey_hwnd_) {
            hotkey_hwnd_ = createHiddenMessageWindow(L"GraphicsUIHotkeyHost");
            if (!hotkey_hwnd_) {
                return std::unexpected(core::ErrorCode::evaluation_failed);
            }
        }
        const UINT fs_mods = mapKeyModifiersToWin32(chord.modifiers);
        const UINT vk = static_cast<UINT>(chord.key);
        if (!RegisterHotKey(hotkey_hwnd_, static_cast<int>(id), fs_mods, vk)) {
            return std::unexpected(core::ErrorCode::busy);
        }
        registered_hotkeys_.insert(id);
        return {};
    }

    core::Result<void> unregisterGlobalHotkey(std::uint32_t id) override {
        if (!hotkey_hwnd_ || !registered_hotkeys_.contains(id)) {
            return std::unexpected(core::ErrorCode::invalid_argument);
        }
        if (!UnregisterHotKey(hotkey_hwnd_, static_cast<int>(id))) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        registered_hotkeys_.erase(id);
        return {};
    }

private:
    HWND hotkey_hwnd_{nullptr};
    std::unordered_set<std::uint32_t> registered_hotkeys_;
};

// 최소 COM IDropTarget 구현체(숨김 HWND OLE Drag&Drop 등록/해제 실기 검증용)다.
class MinimalOleDropTarget final : public IDropTarget {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IDropTarget) {
            *ppv = static_cast<IDropTarget*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_count_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG n = --ref_count_;
        if (n == 0) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject*, DWORD, POINTL, DWORD* pdwEffect) override {
        if (pdwEffect) *pdwEffect = DROPEFFECT_COPY;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* pdwEffect) override {
        if (pdwEffect) *pdwEffect = DROPEFFECT_COPY;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragLeave() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject*, DWORD, POINTL, DWORD* pdwEffect) override {
        if (pdwEffect) *pdwEffect = DROPEFFECT_COPY;
        return S_OK;
    }

private:
    std::atomic<ULONG> ref_count_{1};
};

} // namespace

std::shared_ptr<core::PlatformIntegrationBackend> createWin32PlatformIntegrationBackend() {
    return std::make_shared<Win32PlatformIntegrationBackendImpl>();
}

bool isWin32ShellTrayAvailable() noexcept {
    return FindWindowW(L"Shell_TrayWnd", nullptr) != nullptr;
}

struct Win32SystemTrayIcon::Impl {
    HWND hwnd{nullptr};
    UINT uid{0};
    bool added{false};

    ~Impl() noexcept {
        if (added && hwnd) {
            NOTIFYICONDATAW nid{};
            nid.cbSize = sizeof(nid);
            nid.hWnd = hwnd;
            nid.uID = uid;
            Shell_NotifyIconW(NIM_DELETE, &nid);
            added = false;
        }
        if (hwnd) {
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
    }
};

Win32SystemTrayIcon::Win32SystemTrayIcon(std::unique_ptr<Impl> impl) noexcept
    : impl_(std::move(impl)) {}

Win32SystemTrayIcon::~Win32SystemTrayIcon() noexcept = default;

core::Result<std::unique_ptr<Win32SystemTrayIcon>> Win32SystemTrayIcon::create(
    std::uint32_t icon_uid,
    std::string_view tooltip_utf8) {
    if (icon_uid == 0) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }
    auto wtip = utf8ToWide(tooltip_utf8);
    if (!wtip) {
        return std::unexpected(wtip.error());
    }
    auto impl = std::make_unique<Impl>();
    static const wchar_t* const kTrayClassName = L"GraphicsUITrayHiddenWindowClass";
    static bool class_registered = false;
    HINSTANCE hinst = GetModuleHandleW(nullptr);
    if (!class_registered) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = hinst;
        wc.lpszClassName = kTrayClassName;
        if (RegisterClassW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS) {
            class_registered = true;
        }
    }
    impl->hwnd = CreateWindowExW(
        0, kTrayClassName, L"GraphicsUITrayHost",
        WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr, hinst, nullptr);
    if (!impl->hwnd) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    impl->uid = icon_uid;

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = impl->hwnd;
    nid.uID = impl->uid;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_APP + 0x101u;
    nid.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
    wcsncpy_s(nid.szTip, wtip->c_str(), _TRUNCATE);
    if (!Shell_NotifyIconW(NIM_ADD, &nid)) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    impl->added = true;
    return std::unique_ptr<Win32SystemTrayIcon>(new Win32SystemTrayIcon(std::move(impl)));
}

core::Result<void> Win32SystemTrayIcon::updateTooltip(std::string_view tooltip_utf8) {
    if (!impl_ || !impl_->added || !impl_->hwnd) {
        return std::unexpected(core::ErrorCode::closed);
    }
    auto wtip = utf8ToWide(tooltip_utf8);
    if (!wtip) return std::unexpected(wtip.error());

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = impl_->hwnd;
    nid.uID = impl_->uid;
    nid.uFlags = NIF_TIP;
    wcsncpy_s(nid.szTip, wtip->c_str(), _TRUNCATE);
    if (!Shell_NotifyIconW(NIM_MODIFY, &nid)) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    return {};
}

core::Result<void> Win32SystemTrayIcon::showBalloon(const core::SystemNotificationSpec& spec) {
    if (!impl_ || !impl_->added || !impl_->hwnd) {
        return std::unexpected(core::ErrorCode::closed);
    }
    auto wtitle = utf8ToWide(spec.title);
    auto wbody = utf8ToWide(spec.body);
    if (!wtitle || !wbody) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = impl_->hwnd;
    nid.uID = impl_->uid;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO | (spec.silent ? NIIF_NOSOUND : 0u);
    wcsncpy_s(nid.szInfoTitle, wtitle->c_str(), _TRUNCATE);
    wcsncpy_s(nid.szInfo, wbody->c_str(), _TRUNCATE);
    if (!Shell_NotifyIconW(NIM_MODIFY, &nid)) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    return {};
}

bool Win32SystemTrayIcon::isActive() const noexcept {
    return impl_ && impl_->added && impl_->hwnd != nullptr;
}

namespace {

core::Result<Win32AssociationInfo> queryAssocInternal(std::string_view query) {
    auto wq = utf8ToWide(query);
    if (!wq) return std::unexpected(wq.error());

    auto fetchStr = [&](ASSOCSTR kind) -> std::string {
        DWORD cch = 0;
        if (AssocQueryStringW(ASSOCF_NONE, kind, wq->c_str(), nullptr, nullptr, &cch) != S_FALSE || cch == 0) {
            return {};
        }
        std::wstring buf(cch, L'\0');
        if (FAILED(AssocQueryStringW(ASSOCF_NONE, kind, wq->c_str(), nullptr, buf.data(), &cch))) {
            return {};
        }
        while (!buf.empty() && buf.back() == L'\0') buf.pop_back();
        auto u8 = wideToUtf8(buf);
        return u8 ? std::move(*u8) : std::string{};
    };

    Win32AssociationInfo info{};
    info.query = std::string(query);
    info.executable_path = fetchStr(ASSOCSTR_EXECUTABLE);
    info.friendly_app_name = fetchStr(ASSOCSTR_FRIENDLYAPPNAME);
    if (info.executable_path.empty() && info.friendly_app_name.empty()) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    return info;
}

} // namespace

core::Result<Win32AssociationInfo> queryWin32FileAssociation(std::string_view extension_with_dot) {
    if (extension_with_dot.size() < 2 || extension_with_dot.front() != '.' || extension_with_dot.size() > 32) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }
    for (std::size_t i = 1; i < extension_with_dot.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(extension_with_dot[i]);
        if (!std::isalnum(ch) && ch != '_' && ch != '-') {
            return std::unexpected(core::ErrorCode::invalid_argument);
        }
    }
    return queryAssocInternal(extension_with_dot);
}

core::Result<Win32AssociationInfo> queryWin32UriSchemeHandler(std::string_view scheme_name) {
    if (scheme_name.empty() || scheme_name.size() > 32) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }
    for (char c : scheme_name) {
        const unsigned char ch = static_cast<unsigned char>(c);
        if (!std::isalnum(ch) && c != '+' && c != '-' && c != '.') {
            return std::unexpected(core::ErrorCode::invalid_argument);
        }
    }
    return queryAssocInternal(scheme_name);
}

core::Result<Win32DragDropProbeReport> probeWin32OleDragDrop() {
    Win32DragDropProbeReport report{};
    const HRESULT ole_hr = OleInitialize(nullptr);
    const bool need_uninit = SUCCEEDED(ole_hr);
    if (FAILED(ole_hr) && ole_hr != RPC_E_CHANGED_MODE) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    report.ole_initialized = true;

    // 숨김 일반 HWND 생성(WS_POPUP, 미표시 — RegisterDragDrop은 HWND_MESSAGE가 아닌 숨김 일반 창 필요).
    HWND hwnd = CreateWindowExW(
        0, L"STATIC", L"GraphicsUIHiddenDropTarget",
        WS_POPUP, 0, 0, 16, 16, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd) {
        if (need_uninit) OleUninitialize();
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    report.hidden_hwnd_created = true;

    auto* target = new MinimalOleDropTarget();
    const HRESULT reg_hr = RegisterDragDrop(hwnd, target);
    if (SUCCEEDED(reg_hr)) {
        report.drop_target_registered = true;
        if (SUCCEEDED(RevokeDragDrop(hwnd))) {
            report.drop_target_revoked = true;
        }
    }
    target->Release();
    DestroyWindow(hwnd);
    if (need_uninit) OleUninitialize();

    if (!report.drop_target_registered || !report.drop_target_revoked) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    return report;
}

core::Result<Win32NativeUiServicesProbeReport> probeWin32NativeUiServices() {
    Win32NativeUiServicesProbeReport report{};
    HWND hwnd = CreateWindowExW(
        0, L"STATIC", L"GraphicsUIHiddenUiServicesProbe",
        WS_POPUP, 0, 0, 32, 32, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    report.hidden_hwnd_created = true;

    // 1) Per-Window DPI 조회.
    report.window_dpi = static_cast<std::uint32_t>(GetDpiForWindow(hwnd));

    // 2) IMM32 입력 컨텍스트 조회/해제 프로브.
    HIMC himc = ImmGetContext(hwnd);
    if (himc) {
        report.imm32_context_queried = true;
        ImmReleaseContext(hwnd, himc);
    } else {
        // 기본 IME 비활성 창에서도 ImmAssociateContextEx 프로브가 안전하게 동작해야 한다.
        report.imm32_context_queried = (ImmAssociateContextEx(hwnd, nullptr, IACE_DEFAULT) != FALSE);
    }

    // 3) Native Win32 Popup Menu 생성·항목 추가·파괴(화면 표시 없음).
    HMENU hmenu = CreatePopupMenu();
    if (hmenu) {
        report.native_menu_created = true;
        AppendMenuW(hmenu, MF_STRING, 1001, L"&Open");
        AppendMenuW(hmenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hmenu, MF_STRING, 1002, L"E&xit");
        const int cnt = GetMenuItemCount(hmenu);
        report.native_menu_item_count = (cnt > 0) ? static_cast<std::uint32_t>(cnt) : 0u;
        DestroyMenu(hmenu);
    }

    // 4) Native Color / Font Dialog 비대화형 구조체 바인딩 검증(전경 대화상자 미표시).
    COLORREF custom_colors[16]{};
    CHOOSECOLORW cc{};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = hwnd;
    cc.lpCustColors = custom_colors;
    cc.rgbResult = RGB(37, 99, 235);
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;
    report.color_dialog_struct_valid = (cc.lStructSize == sizeof(CHOOSECOLORW) && cc.hwndOwner == hwnd);

    LOGFONTW lf{};
    lf.lfHeight = -16;
    lf.lfWeight = FW_NORMAL;
    wcsncpy_s(lf.lfFaceName, L"Segoe UI", _TRUNCATE);
    CHOOSEFONTW cf{};
    cf.lStructSize = sizeof(cf);
    cf.hwndOwner = hwnd;
    cf.lpLogFont = &lf;
    cf.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT;
    report.font_dialog_struct_valid = (cf.lStructSize == sizeof(CHOOSEFONTW) && cf.hwndOwner == hwnd);

    DestroyWindow(hwnd);
    return report;
}

core::Result<std::string> readWin32ClipboardUtf8() {
    if (!OpenClipboard(nullptr)) {
        return std::unexpected(core::ErrorCode::busy);
    }
    struct Guard {
        ~Guard() noexcept { CloseClipboard(); }
    } guard;

    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) {
        return std::string{};
    }
    HANDLE hdata = GetClipboardData(CF_UNICODETEXT);
    if (!hdata) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    const auto* wptr = static_cast<const wchar_t*>(GlobalLock(hdata));
    if (!wptr) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    std::wstring copy(wptr);
    GlobalUnlock(hdata);
    return wideToUtf8(copy);
}

core::Result<void> writeWin32ClipboardUtf8(std::string_view utf8_text) {
    auto wtext = utf8ToWide(utf8_text);
    if (!wtext) return std::unexpected(wtext.error());

    if (!OpenClipboard(nullptr)) {
        return std::unexpected(core::ErrorCode::busy);
    }
    struct Guard {
        ~Guard() noexcept { CloseClipboard(); }
    } guard;

    if (!EmptyClipboard()) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    const std::size_t bytes = (wtext->size() + 1) * sizeof(wchar_t);
    HGLOBAL hmem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hmem) {
        return std::unexpected(core::ErrorCode::out_of_memory);
    }
    void* dst = GlobalLock(hmem);
    if (!dst) {
        GlobalFree(hmem);
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    std::memcpy(dst, wtext->c_str(), bytes);
    GlobalUnlock(hmem);
    if (!SetClipboardData(CF_UNICODETEXT, hmem)) {
        GlobalFree(hmem);
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    // SetClipboardData 성공 시 OS가 hmem 소유권을 가져간다.
    return {};
}

} // namespace graphics_ui::platform

#endif // defined(_WIN32)
