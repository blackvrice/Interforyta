#include <graphics-ui/platform/win32_native_services.hpp>

#if defined(_WIN32)

#include <windows.h>
#include <dwrite_2.h>
#include <knownfolders.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <string>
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

class Win32PlatformIntegrationBackendImpl final : public core::PlatformIntegrationBackend {
public:
    core::PlatformCapabilities capabilities() const noexcept override {
        core::PlatformCapabilities c{};
        c.clipboard = true;
        c.os_file_drag_drop = true;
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

    core::Result<void> showNotification(const core::SystemNotificationSpec&) override {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    core::Result<void> registerGlobalHotkey(std::uint32_t, core::KeyChord) override {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    core::Result<void> unregisterGlobalHotkey(std::uint32_t) override {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
};

} // namespace

std::shared_ptr<core::PlatformIntegrationBackend> createWin32PlatformIntegrationBackend() {
    return std::make_shared<Win32PlatformIntegrationBackendImpl>();
}

} // namespace graphics_ui::platform

#endif // defined(_WIN32)
