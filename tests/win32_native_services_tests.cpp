#include <graphics-ui/platform/win32_native_services.hpp>

#include <iostream>

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

} // namespace

int main() {
    using namespace graphics_ui::core;
    using namespace graphics_ui::platform;

    // 1) 실제 Windows COM IFileOpenDialog 비대화형(Show 미호출) 구성 프로브.
    {
        NativeFileDialogSpec open_spec{};
        open_spec.kind = FileDialogKind::open_multiple_files;
        open_spec.title = "Open GraphicsUI Files";
        open_spec.filters = {
            FileDialogFilter{"GraphicsUI Markup", {"*.gxml", "*.gcss"}},
            FileDialogFilter{"All Files", {"*.*"}},
        };
        open_spec.default_filter_index = 0;
        auto probe = probeWin32FileDialogConfiguration(open_spec);
        expect(static_cast<bool>(probe), "Win32 IFileOpenDialog COM probe succeeds");
        if (probe) {
            expect(probe.value().com_initialized && probe.value().dialog_created &&
                       probe.value().options_applied && probe.value().filters_applied &&
                       probe.value().applied_filter_count == 2,
                   "IFileOpenDialog options and 2 filters applied via COM");
        }
    }

    // 2) 실제 Windows COM IFileSaveDialog 비대화형 구성 프로브.
    {
        NativeFileDialogSpec save_spec{};
        save_spec.kind = FileDialogKind::save_file;
        save_spec.title = "Export PDF";
        save_spec.default_file_name = "report";
        save_spec.default_extension = "pdf";
        save_spec.filters = {FileDialogFilter{"PDF Document", {"*.pdf"}}};
        auto probe = probeWin32FileDialogConfiguration(save_spec);
        expect(static_cast<bool>(probe) && probe.value().dialog_created && probe.value().applied_filter_count == 1,
               "Win32 IFileSaveDialog COM probe succeeds");
    }

    // 3) 실제 Windows COM 폴더 선택기(FOS_PICKFOLDERS) 프로브.
    {
        NativeFileDialogSpec folder_spec{};
        folder_spec.kind = FileDialogKind::select_folder;
        folder_spec.title = "Select Workspace Folder";
        auto probe = probeWin32FileDialogConfiguration(folder_spec);
        expect(static_cast<bool>(probe) && probe.value().dialog_created && probe.value().options_applied,
               "Win32 Folder picker COM probe succeeds");
    }

    // 4) 실제 Windows DirectWrite IDWriteFactory2 컬러 이모지(COLR/CPAL) 레이어 분석 검증.
    {
        auto analysis = analyzeWin32ColorEmojiRun("😀", 24.0f, "Segoe UI Emoji");
        expect(static_cast<bool>(analysis), "DirectWrite Segoe UI Emoji analysis succeeds");
        if (analysis) {
            expect(analysis.value().color_layers_supported, "Segoe UI Emoji supports COLR/CPAL color glyph layers");
            expect(analysis.value().layer_count >= 2, "Grinning face emoji has >= 2 color layers");
            std::cout << "  [DirectWrite ColorEmoji] font=\"" << analysis.value().font_family
                      << "\" layers=" << analysis.value().layer_count << "\n";
        }
    }

    if (g_failures == 0) {
        std::cout << "win32_native_services_contracts PASS (COM IFileOpenDialog/IFileSaveDialog/FolderPicker + DirectWrite COLR/CPAL ColorEmoji)\n";
        return 0;
    }
    std::cerr << "win32_native_services_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}
