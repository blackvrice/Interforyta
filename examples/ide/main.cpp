#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <windowsx.h>

#include <graphics-ui/core/build_pipeline.hpp>
#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/ide_workspace.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/syntax.hpp>
#include <graphics-ui/core/terminal_git.hpp>
#include <graphics-ui/core/text_document.hpp>
#include <graphics-ui/core/workspace_index.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace graphics_ui;
namespace fs = std::filesystem;

constexpr core::FontId kUiFont = 1;
constexpr core::FontId kMonoFont = 2;

struct Palette {
    core::RenderColor bg{24, 26, 31, 255};
    core::RenderColor toolbar{32, 35, 42, 255};
    core::RenderColor sidebar{28, 31, 38, 255};
    core::RenderColor editor_bg{20, 22, 27, 255};
    core::RenderColor output_bg{22, 24, 29, 255};
    core::RenderColor status_bar{0, 102, 184, 255};
    core::RenderColor border{54, 59, 70, 255};
    core::RenderColor tab_active{38, 43, 54, 255};
    core::RenderColor tab_inactive{28, 31, 38, 255};
    core::RenderColor button_bg{48, 55, 68, 255};
    core::RenderColor accent{82, 168, 255, 255};
    core::RenderColor text_primary{228, 232, 240, 255};
    core::RenderColor text_muted{148, 158, 174, 255};
    core::RenderColor text_error{244, 112, 103, 255};
    core::RenderColor text_warn{232, 188, 92, 255};
    core::RenderColor text_ok{120, 214, 146, 255};
};

core::RenderColor syntaxColor(core::SyntaxTokenKind kind) noexcept {
    switch (kind) {
        case core::SyntaxTokenKind::comment: return {112, 128, 144, 255};
        case core::SyntaxTokenKind::string_literal: return {152, 195, 121, 255};
        case core::SyntaxTokenKind::number_literal: return {209, 154, 102, 255};
        case core::SyntaxTokenKind::keyword: return {198, 120, 221, 255};
        case core::SyntaxTokenKind::type_name: return {229, 192, 123, 255};
        case core::SyntaxTokenKind::tag_name: return {224, 108, 117, 255};
        case core::SyntaxTokenKind::attribute_name: return {209, 154, 102, 255};
        case core::SyntaxTokenKind::property_name: return {86, 182, 194, 255};
        case core::SyntaxTokenKind::preprocessor: return {97, 175, 239, 255};
        case core::SyntaxTokenKind::error: return {244, 112, 103, 255};
        default: return {224, 228, 236, 255};
    }
}

core::SyntaxLanguage toSyntaxLanguage(core::IdeDocumentLanguage lang) noexcept {
    switch (lang) {
        case core::IdeDocumentLanguage::cpp: return core::SyntaxLanguage::cpp;
        case core::IdeDocumentLanguage::gxml: return core::SyntaxLanguage::gxml;
        case core::IdeDocumentLanguage::gcss: return core::SyntaxLanguage::gcss;
        default: return core::SyntaxLanguage::plain_text;
    }
}

struct ProcessResult {
    bool launched{false};
    std::int32_t exit_code{-1};
    std::string output;
};

// 실제 Windows 자식 프로세스를 숨김 콘솔 파이프로 실행해 stdout/stderr를 수집한다.
ProcessResult runWindowsCommand(const std::string& command_line, const fs::path& working_dir) {
    ProcessResult res;
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE read_pipe = nullptr;
    HANDLE write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
        res.output = "CreatePipe failed\n";
        return res;
    }
    SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = write_pipe;
    si.hStdError = write_pipe;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi{};
    std::string mutable_cmd = "cmd.exe /C " + command_line;
    std::string work_str = working_dir.empty() ? std::string() : working_dir.string();

    const BOOL ok = CreateProcessA(
        nullptr,
        mutable_cmd.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        work_str.empty() ? nullptr : work_str.c_str(),
        &si,
        &pi);
    CloseHandle(write_pipe);

    if (!ok) {
        CloseHandle(read_pipe);
        res.output = "CreateProcessA failed for command: " + command_line + "\n";
        return res;
    }

    res.launched = true;
    char buf[4096];
    DWORD bytes_read = 0;
    while (ReadFile(read_pipe, buf, sizeof(buf), &bytes_read, nullptr) && bytes_read > 0) {
        res.output.append(buf, bytes_read);
        if (res.output.size() > 512u * 1024u) break;
    }

    WaitForSingleObject(pi.hProcess, 15000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    res.exit_code = static_cast<std::int32_t>(code);

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(read_pipe);
    return res;
}

std::optional<std::string> readTextFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool writeTextFile(const fs::path& p, std::string_view utf8) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
    return out.good();
}

struct HitRegion {
    core::LayoutRect rect;
    std::string kind;   // "button", "file", "tab"
    std::string target; // action name, relative path, or tab_id
};

class NativeIdeApp {
public:
    bool init(bool use_warp, bool presentation_mode, const fs::path& project_root, std::string build_cmd) {
        project_root_ = fs::absolute(project_root);
        build_command_ = build_cmd.empty() ? "cmake --version" : std::move(build_cmd);

        auto sh = core::IdeWorkspaceShell::create();
        auto idx = core::WorkspaceIndex::create();
        auto bp = core::BuildPipelineModel::create();
        auto git = core::GitWorkspaceModel::create();
        if (!sh || !idx || !bp || !git) return false;
        shell_ = std::move(*sh);
        index_ = std::move(*idx);
        build_ = std::move(*bp);
        git_ = std::move(*git);

        // 빌드 프리셋 로드 (자동 실행 없음 계약 보존)
        core::BuildPreset preset;
        preset.name = "win-release";
        preset.display_name = "Windows Release";
        preset.generator = "Ninja";
        preset.binary_dir = "out/build";
        preset.build_type = "Release";
        preset.enable_aot = true;
        if (!build_->loadPresets({preset})) return false;

        // 실제 디스크 프로젝트 스캔 및 열기
        if (!openDiskProject(project_root_)) return false;

        // 실제 읽기 전용 git status 조회 (암묵적 변경 0)
        refreshGitStatus();

        // D3D12 SdkRenderer 초기화
        sdk::Options opts;
        opts.backend = sdk::Backend::d3d12;
        opts.adapter_class = use_warp ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
        opts.surface = presentation_mode ? sdk::SurfaceKind::presentation : sdk::SurfaceKind::offscreen;
        opts.validation = use_warp;
        auto rend = sdk::Renderer::create(opts);
        if (!rend && !use_warp) {
            opts.adapter_class = sdk::AdapterClass::software;
            rend = sdk::Renderer::create(opts);
        }
        if (!rend) {
            std::cerr << "SdkRenderer::create failed: " << rend.error().message << "\n";
            return false;
        }
        renderer_ = std::move(*rend);
        if (!renderer_->registerFont(kUiFont, "Segoe UI")) return false;
        if (!renderer_->registerFont(kMonoFont, "Consolas")) return false;
        return true;
    }

    bool openDiskProject(const fs::path& root) {
        if (!fs::exists(root) || !fs::is_directory(root)) return false;
        std::vector<core::IdeFileEntry> entries;
        std::error_code ec;
        std::size_t scanned = 0;

        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
             it != end && scanned < 200;
             it.increment(ec)) {
            if (ec) {
                ec.clear();
                continue;
            }
            const fs::path rel = fs::relative(it->path(), root, ec);
            if (ec) continue;
            std::string rel_str = rel.generic_string();
            if (rel_str.starts_with(".git") || rel_str.starts_with("out") || rel_str.starts_with("build") ||
                rel_str.starts_with(".deps") || rel_str.starts_with("node_modules")) {
                it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file(ec)) continue;
            const std::string ext = it->path().extension().string();
            if (ext != ".cpp" && ext != ".hpp" && ext != ".h" && ext != ".gxml" && ext != ".gcss" &&
                ext != ".txt" && ext != ".md" && ext != ".json" && ext != ".py") {
                continue;
            }

            entries.push_back(core::IdeFileEntry{rel_str, false, core::IdeWorkspaceShell::inferLanguage(rel_str)});
            if (const auto content = readTextFile(it->path()); content && content->size() <= 128u * 1024u) {
                (void)index_->upsertFile(rel_str, *content);
            }
            ++scanned;
        }

        std::sort(entries.begin(), entries.end(), [](const core::IdeFileEntry& a, const core::IdeFileEntry& b) {
            return a.path < b.path;
        });

        const std::string proj_name = root.filename().empty() ? root.string() : root.filename().string();
        const auto open_res = shell_->openProject(core::IdeProjectSpec{proj_name, root.generic_string(), entries}, true);
        if (!open_res || !open_res->allowed) return false;

        if (!entries.empty()) {
            (void)openFileTab(entries.front().path);
        }
        return true;
    }

    bool openFileTab(std::string_view rel_path) {
        const fs::path full = project_root_ / fs::path(std::string(rel_path));
        const auto content = readTextFile(full);
        if (!content) return false;
        const auto tab = shell_->openDocument(rel_path, *content);
        if (!tab) return false;
        status_note_ = "Opened " + std::string(rel_path);
        return true;
    }

    bool appendTextToActiveTab(std::string_view utf8_text) {
        const auto active = shell_->activeDocument();
        if (!active || !*active) return false;
        const auto info = shell_->documentInfo(**active);
        const auto text = shell_->documentText(**active);
        if (!info || !text) return false;
        const std::size_t end_off = text->size();
        const auto edited = shell_->editDocument(
            **active, info->revision, core::TextDocumentEdit{end_off, end_off, std::string(utf8_text)});
        if (!edited) return false;
        status_note_ = "Edited " + info->path + " (rev " + std::to_string(edited->revision) + ")";
        return true;
    }

    bool backspaceActiveTab() {
        const auto active = shell_->activeDocument();
        if (!active || !*active) return false;
        const auto info = shell_->documentInfo(**active);
        const auto text = shell_->documentText(**active);
        if (!info || !text || text->empty()) return false;
        std::size_t start = text->size() - 1;
        while (start > 0 && (static_cast<unsigned char>((*text)[start]) & 0xC0u) == 0x80u) --start;
        const auto edited = shell_->editDocument(
            **active, info->revision, core::TextDocumentEdit{start, text->size(), ""});
        if (!edited) return false;
        status_note_ = "Edited " + info->path;
        return true;
    }

    bool saveActiveTabToDisk() {
        const auto active = shell_->activeDocument();
        if (!active || !*active) return false;
        const auto info = shell_->documentInfo(**active);
        if (!info) return false;
        const auto res = shell_->saveDocument(**active, [&](std::string_view rel, std::string_view utf8) -> core::Result<void> {
            const fs::path full = project_root_ / fs::path(std::string(rel));
            if (!writeTextFile(full, utf8)) return std::unexpected(core::ErrorCode::evaluation_failed);
            return {};
        });
        if (!res) {
            status_note_ = "Save failed: " + info->path;
            return false;
        }
        status_note_ = "Saved " + info->path;
        refreshGitStatus();
        return true;
    }

    bool runBuildCommand() {
        const auto run_id = build_->startRun(core::BuildStage::build, "win-release", "IDE");
        if (!run_id) return false;
        const ProcessResult proc = runWindowsCommand(build_command_, project_root_);
        (void)build_->appendOutput(*run_id, proc.output);
        const auto summary = build_->finishRun(*run_id, proc.exit_code);
        if (!summary) return false;
        status_note_ = (summary->state == core::BuildRunState::succeeded)
                           ? "Build succeeded (exit 0)"
                           : ("Build finished (exit " + std::to_string(proc.exit_code) + ")");
        return true;
    }

    void refreshGitStatus() {
        const ProcessResult br = runWindowsCommand("git rev-parse --abbrev-ref HEAD", project_root_);
        const ProcessResult st = runWindowsCommand("git status --porcelain=v1", project_root_);
        if (!br.launched || br.exit_code != 0 || !st.launched || st.exit_code != 0) {
            (void)git_->setToolAvailable(false, "no git repo");
            return;
        }
        (void)git_->setToolAvailable(true, "git");
        std::string branch = br.output;
        while (!branch.empty() && (branch.back() == '\r' || branch.back() == '\n')) branch.pop_back();
        (void)git_->loadStatusPorcelain(branch.empty() ? "HEAD" : branch, st.output);
    }

    core::Result<core::DisplayList> buildFrame(double width, double height) {
        hit_regions_.clear();
        auto tree_res = core::ComponentTree::create();
        if (!tree_res) return std::unexpected(tree_res.error());
        auto& tree = **tree_res;
        if (!tree.commit(std::array<core::ComponentSpec, 1>{{{std::nullopt, 1, 1}}})) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        const auto snap = tree.snapshot();
        if (!snap || snap->components.empty()) return std::unexpected(core::ErrorCode::evaluation_failed);
        const core::ComponentHandle root = snap->components.front().handle;

        core::LayoutStyle root_style;
        root_style.kind = core::LayoutKind::leaf;
        root_style.preferred_width = width;
        root_style.preferred_height = height;
        const std::array<core::LayoutNode, 1> inputs{{core::LayoutNode{root, root_style}}};
        const auto measured = core::measureLayout(*snap, inputs, core::LayoutConstraints{0, width, 0, height});
        if (!measured) return std::unexpected(measured.error());
        const auto frame = core::arrangeLayout(*measured, core::LayoutPoint{0, 0});
        if (!frame) return std::unexpected(frame.error());

        std::vector<core::DrawCommand> draws;
        const Palette pal;

        const double toolbar_h = 38.0;
        const double status_h = 26.0;
        const double sidebar_w = std::min(260.0, width * 0.25);
        const double output_h = std::min(190.0, height * 0.28);
        const double main_y = toolbar_h;
        const double main_h = std::max(100.0, height - toolbar_h - status_h);
        const double editor_x = sidebar_w;
        const double editor_w = std::max(200.0, width - sidebar_w);
        const double editor_h = std::max(120.0, main_h - output_h);
        const double tab_h = 30.0;

        // 1. 전체 배경 및 상단 툴바
        draws.push_back(core::FillRect{{0, 0, width, height}, pal.bg});
        draws.push_back(core::FillRect{{0, 0, width, toolbar_h}, pal.toolbar});
        draws.push_back(core::FillRect{{0, toolbar_h - 1, width, 1}, pal.border});

        const std::string title =
            "GraphicsUI Native IDE - " + (shell_->activeProject() ? shell_->activeProject()->name : "Start");
        draws.push_back(core::DrawText{{12, 9, 420, 22}, kUiFont, 14.0, title, pal.text_primary});

        auto add_button = [&](double x, double w, std::string_view label, std::string_view action) {
            core::LayoutRect r{x, 6, w, 26};
            draws.push_back(core::FillRect{r, pal.button_bg});
            draws.push_back(core::DrawText{{x + 10, 10, w - 16, 20}, kUiFont, 12.5, std::string(label), pal.text_primary});
            hit_regions_.push_back(HitRegion{r, "button", std::string(action)});
        };
        add_button(width - 330.0, 96.0, "Save (Ctrl+S)", "save");
        add_button(width - 224.0, 96.0, "Build (F7)", "build");
        add_button(width - 118.0, 106.0, "Git Refresh", "git");

        // 2. 좌측 Explorer 패널
        draws.push_back(core::FillRect{{0, main_y, sidebar_w, main_h}, pal.sidebar});
        draws.push_back(core::FillRect{{sidebar_w - 1, main_y, 1, main_h}, pal.border});
        draws.push_back(core::DrawText{{10, main_y + 8, sidebar_w - 20, 20}, kUiFont, 12.0, "EXPLORER", pal.text_muted});

        const auto active_tab = shell_->activeDocument();
        std::string active_path;
        if (active_tab && *active_tab) {
            if (const auto info = shell_->documentInfo(**active_tab); info) active_path = info->path;
        }

        double fy = main_y + 32.0;
        const std::size_t max_files = static_cast<std::size_t>(std::max(0.0, (main_h - 36.0) / 22.0));
        const auto& files = shell_->projectFiles();
        for (std::size_t i = 0; i < files.size() && i < max_files; ++i) {
            const core::LayoutRect row{4, fy, sidebar_w - 10, 20};
            if (files[i].path == active_path) {
                draws.push_back(core::FillRect{row, pal.tab_active});
            }
            draws.push_back(core::DrawText{{12, fy + 2, sidebar_w - 24, 18}, kUiFont, 12.0, files[i].path, pal.text_primary});
            hit_regions_.push_back(HitRegion{row, "file", files[i].path});
            fy += 22.0;
        }

        // 3. 중앙 문서 탭 바 + 구문 강조 코드 에디터
        draws.push_back(core::FillRect{{editor_x, main_y, editor_w, tab_h}, pal.toolbar});
        draws.push_back(core::FillRect{{editor_x, main_y + tab_h - 1, editor_w, 1}, pal.border});
        if (const auto tabs = shell_->openDocuments(); tabs) {
            double tx = editor_x + 4.0;
            for (const auto& t : *tabs) {
                const bool is_active = active_tab && *active_tab && (**active_tab == t.tab_id);
                const std::string label = t.path + (t.dirty ? " *" : "");
                const double tw = std::min(220.0, std::max(100.0, static_cast<double>(label.size()) * 8.0 + 24.0));
                if (tx + tw > width) break;
                const core::LayoutRect tr{tx, main_y + 2, tw, tab_h - 3};
                draws.push_back(core::FillRect{tr, is_active ? pal.tab_active : pal.tab_inactive});
                if (is_active) draws.push_back(core::FillRect{{tx, main_y + 2, tw, 2}, pal.accent});
                draws.push_back(core::DrawText{{tx + 8, main_y + 7, tw - 14, 18}, kUiFont, 12.0, label, pal.text_primary});
                hit_regions_.push_back(HitRegion{tr, "tab", std::to_string(t.tab_id)});
                tx += tw + 3.0;
            }
        }

        const double code_y = main_y + tab_h;
        const double code_h = std::max(40.0, editor_h - tab_h);
        draws.push_back(core::FillRect{{editor_x, code_y, editor_w, code_h}, pal.editor_bg});

        if (active_tab && *active_tab) {
            const auto info = shell_->documentInfo(**active_tab);
            const auto text = shell_->documentText(**active_tab);
            if (info && text) {
                auto doc = core::TextDocument::create(*text);
                auto hl = core::SyntaxHighlighter::create(toSyntaxLanguage(info->language));
                if (doc && hl && (*hl)->sync(**doc)) {
                    const std::size_t line_count = (*doc)->lineCount();
                    const std::size_t vis_lines = static_cast<std::size_t>(std::max(1.0, (code_h - 12.0) / 19.0));
                    double ly = code_y + 8.0;
                    for (std::size_t ln = 0; ln < line_count && ln < vis_lines; ++ln) {
                        draws.push_back(core::DrawText{
                            {editor_x + 8, ly, 42, 18}, kMonoFont, 12.5, std::to_string(ln + 1), pal.text_muted});
                        const auto line_text = (*doc)->lineText(ln);
                        const auto spans = (*hl)->lineSpans((*doc)->revision(), ln);
                        if (line_text && !line_text->empty()) {
                            // 대표 구문 토큰 색상 또는 기본 텍스트로 행 렌더링
                            core::RenderColor line_col = pal.text_primary;
                            if (spans && !spans->spans.empty()) {
                                for (const auto& sp : spans->spans) {
                                    if (sp.kind != core::SyntaxTokenKind::plain &&
                                        sp.kind != core::SyntaxTokenKind::punctuation) {
                                        line_col = syntaxColor(sp.kind);
                                        break;
                                    }
                                }
                            }
                            draws.push_back(core::DrawText{
                                {editor_x + 56, ly, editor_w - 68, 18}, kMonoFont, 13.0, *line_text, line_col});
                        }
                        ly += 19.0;
                    }
                }
            }
        }

        // 4. 하단 Output / Build 패널
        const double out_y = main_y + editor_h;
        draws.push_back(core::FillRect{{editor_x, out_y, editor_w, output_h}, pal.output_bg});
        draws.push_back(core::FillRect{{editor_x, out_y, editor_w, 1}, pal.border});
        const std::string out_header =
            "OUTPUT / BUILD  (runs: " + std::to_string(build_->runCount()) +
            ", errors: " + std::to_string(build_->summary().error_count) +
            ", warnings: " + std::to_string(build_->summary().warning_count) + ")";
        draws.push_back(core::DrawText{{editor_x + 10, out_y + 6, editor_w - 20, 18}, kUiFont, 12.0, out_header, pal.text_muted});

        double oy = out_y + 28.0;
        const auto& out_lines = build_->outputLines();
        const std::size_t max_out = static_cast<std::size_t>(std::max(1.0, (output_h - 32.0) / 17.0));
        const std::size_t start_out = out_lines.size() > max_out ? (out_lines.size() - max_out) : 0;
        for (std::size_t i = start_out; i < out_lines.size(); ++i) {
            draws.push_back(core::DrawText{{editor_x + 10, oy, editor_w - 20, 16}, kMonoFont, 12.0, out_lines[i], pal.text_ok});
            oy += 17.0;
        }

        // 5. 최하단 Status Bar (Git 브랜치/변경 수, 인덱스 수, 어댑터, 상태 메시지)
        const double sy = height - status_h;
        draws.push_back(core::FillRect{{0, sy, width, status_h}, pal.status_bar});
        const std::string git_part =
            git_->toolAvailable()
                ? ("Git: " + git_->branchName() + " (" + std::to_string(git_->entries().size()) + " changed)")
                : "Git: N/A";
        const std::string adapter_part =
            renderer_->selection().adapter ? renderer_->selection().adapter->name : "D3D12";
        const std::string status_text =
            git_part + "  |  Indexed: " + std::to_string(index_->fileCount()) +
            "  |  " + status_note_ + "  |  GPU: " + adapter_part;
        draws.push_back(core::DrawText{{10, sy + 5, width - 20, 18}, kUiFont, 12.0, status_text, {255, 255, 255, 255}});

        const std::array<core::RenderNode, 1> rnodes{{core::RenderNode{root, true, draws}}};
        return core::buildDisplayList(*frame, rnodes);
    }

    void handleClick(double x, double y) {
        for (const auto& h : hit_regions_) {
            if (x >= h.rect.x && x <= h.rect.x + h.rect.width &&
                y >= h.rect.y && y <= h.rect.y + h.rect.height) {
                if (h.kind == "file") {
                    (void)openFileTab(h.target);
                } else if (h.kind == "tab") {
                    const auto id = static_cast<core::TabId>(std::stoull(h.target));
                    (void)shell_->activateDocument(id);
                } else if (h.kind == "button") {
                    if (h.target == "save") (void)saveActiveTabToDisk();
                    else if (h.target == "build") (void)runBuildCommand();
                    else if (h.target == "git") refreshGitStatus();
                }
                return;
            }
        }
    }

    sdk::Renderer& renderer() noexcept { return *renderer_; }
    core::IdeWorkspaceShell& shell() noexcept { return *shell_; }
    core::BuildPipelineModel& build() noexcept { return *build_; }
    core::GitWorkspaceModel& git() noexcept { return *git_; }
    core::WorkspaceIndex& index() noexcept { return *index_; }

private:
    fs::path project_root_;
    std::string build_command_;
    std::string status_note_{"Ready"};
    std::unique_ptr<core::IdeWorkspaceShell> shell_;
    std::unique_ptr<core::WorkspaceIndex> index_;
    std::unique_ptr<core::BuildPipelineModel> build_;
    std::unique_ptr<core::GitWorkspaceModel> git_;
    std::unique_ptr<sdk::Renderer> renderer_;
    std::vector<HitRegion> hit_regions_;
};

int runOffscreenVerification(bool use_warp) {
    // 격리된 임시 디스크 프로젝트 생성 (전경 창 0)
    const fs::path temp_proj = fs::temp_directory_path() / "graphicsui_ide_mvp_verify";
    std::error_code ec;
    fs::remove_all(temp_proj, ec);
    fs::create_directories(temp_proj / "src", ec);
    fs::create_directories(temp_proj / "ui", ec);
    if (!writeTextFile(temp_proj / "CMakeLists.txt", "cmake_minimum_required(VERSION 3.25)\nproject(IdeVerify)\n") ||
        !writeTextFile(temp_proj / "src" / "main.cpp", "#include <iostream>\nint main() {\n    return 0;\n}\n") ||
        !writeTextFile(temp_proj / "ui" / "view.gxml", "<Column id=\"root\"><Button id=\"ok\" text=\"OK\"/></Column>\n")) {
        std::cerr << "Failed to create temporary verification project\n";
        return 1;
    }

    NativeIdeApp app;
    if (!app.init(use_warp, false, temp_proj, "echo src/main.cpp(3,5): warning C4101: unused && echo BuildDone")) {
        std::cerr << "NativeIdeApp::init failed\n";
        return 1;
    }

    // 1. 열기 시 자동 빌드 실행 금지 계약 확인
    if (app.build().runCount() != 0 || app.git().mutationCount() != 0 || app.index().fileCount() < 3) {
        std::cerr << "Initial project/build/git invariants failed\n";
        return 1;
    }

    // 2. 편집 전 D3D12 오프스크린 렌더링
    const auto list1 = app.buildFrame(1280.0, 720.0);
    if (!list1) return 1;
    const auto out1 = app.renderer().render(
        *list1, sdk::OffscreenTarget{1280, 720, sdk::Format::rgba8_unorm, {24, 26, 31, 255}});
    if (!out1 || !std::holds_alternative<sdk::OffscreenImage>(*out1)) {
        std::cerr << "First D3D12 offscreen render failed\n";
        return 1;
    }
    const auto& img1 = std::get<sdk::OffscreenImage>(*out1);
    if (img1.validation_errors && *img1.validation_errors != 0) {
        std::cerr << "D3D12 validation errors: " << *img1.validation_errors << "\n";
        return 1;
    }

    // 3. 실제 파일 열기 -> 편집 -> 실제 디스크 저장 -> 실제 프로세스 빌드 실행
    if (!app.openFileTab("src/main.cpp")) return 1;
    if (!app.appendTextToActiveTab("// edited by Native IDE\n")) return 1;
    if (!app.saveActiveTabToDisk()) return 1;
    const auto saved = readTextFile(temp_proj / "src" / "main.cpp");
    if (!saved || saved->find("// edited by Native IDE") == std::string::npos) {
        std::cerr << "Disk save verification failed\n";
        return 1;
    }

    if (!app.runBuildCommand()) return 1;
    if (app.build().runCount() != 1 || app.build().summary().state != core::BuildRunState::succeeded ||
        app.build().summary().warning_count != 1) {
        std::cerr << "Real process build & diagnostic parsing failed\n";
        return 1;
    }

    // 4. 편집+빌드 후 두 번째 D3D12 오프스크린 렌더링 및 픽셀 변화 검증
    const auto list2 = app.buildFrame(1280.0, 720.0);
    if (!list2) return 1;
    const auto out2 = app.renderer().render(
        *list2, sdk::OffscreenTarget{1280, 720, sdk::Format::rgba8_unorm, {24, 26, 31, 255}});
    if (!out2 || !std::holds_alternative<sdk::OffscreenImage>(*out2)) {
        std::cerr << "Second D3D12 offscreen render failed\n";
        return 1;
    }
    const auto& img2 = std::get<sdk::OffscreenImage>(*out2);
    if (img2.validation_errors && *img2.validation_errors != 0) {
        std::cerr << "Second frame D3D12 validation errors: " << *img2.validation_errors << "\n";
        return 1;
    }

    std::size_t changed_pixels = 0;
    for (std::size_t i = 0; i < img1.pixels.size() && i < img2.pixels.size(); ++i) {
        if (img1.pixels[i] != img2.pixels[i]) ++changed_pixels;
    }
    if (changed_pixels < 500) {
        std::cerr << "Expected visible D3D12 pixel changes after edit/build, got " << changed_pixels << "\n";
        return 1;
    }

    fs::remove_all(temp_proj, ec);
    std::cout << "sdk_ide_mvp_warp PASS (changed_pixels=" << changed_pixels
              << ", diagnostics=" << app.build().diagnostics().size() << ")\n";
    return 0;
}

struct InteractiveWindowState {
    NativeIdeApp* app{};
    std::uint32_t width{1280};
    std::uint32_t height{720};
    bool dirty{true};
};

LRESULT CALLBACK ideWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<InteractiveWindowState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_NCCREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return TRUE;
        }
        case WM_SIZE:
            if (st && st->app) {
                const std::uint32_t w = LOWORD(lp);
                const std::uint32_t h = HIWORD(lp);
                if (w > 0 && h > 0) {
                    st->width = w;
                    st->height = h;
                    (void)st->app->renderer().resizeSurface(w, h);
                    st->dirty = true;
                }
            }
            return 0;
        case WM_LBUTTONDOWN:
            if (st && st->app) {
                st->app->handleClick(static_cast<double>(GET_X_LPARAM(lp)), static_cast<double>(GET_Y_LPARAM(lp)));
                st->dirty = true;
            }
            return 0;
        case WM_KEYDOWN:
            if (st && st->app) {
                const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                if (ctrl && wp == 'S') {
                    (void)st->app->saveActiveTabToDisk();
                    st->dirty = true;
                } else if (wp == VK_F7) {
                    (void)st->app->runBuildCommand();
                    st->dirty = true;
                } else if (wp == VK_F5) {
                    st->app->refreshGitStatus();
                    st->dirty = true;
                } else if (wp == VK_BACK) {
                    (void)st->app->backspaceActiveTab();
                    st->dirty = true;
                } else if (wp == VK_RETURN) {
                    (void)st->app->appendTextToActiveTab("\n");
                    st->dirty = true;
                }
            }
            return 0;
        case WM_CHAR:
            if (st && st->app && wp >= 0x20 && wp != 0x7F) {
                const wchar_t wc = static_cast<wchar_t>(wp);
                char utf8[8]{};
                const int len = WideCharToMultiByte(CP_UTF8, 0, &wc, 1, utf8, sizeof(utf8), nullptr, nullptr);
                if (len > 0) {
                    (void)st->app->appendTextToActiveTab(std::string_view(utf8, static_cast<std::size_t>(len)));
                    st->dirty = true;
                }
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

int runInteractiveWindow(bool use_warp, const fs::path& project_root, const std::string& build_cmd) {
    NativeIdeApp app;
    if (!app.init(use_warp, true, project_root, build_cmd)) return 1;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ideWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"GraphicsUINativeIdeWindow";
    RegisterClassExW(&wc);

    InteractiveWindowState state{&app, 1280, 720, true};
    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"GraphicsUI Native IDE (D3D12)",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        1280,
        720,
        nullptr,
        nullptr,
        wc.hInstance,
        &state);
    if (!hwnd) return 1;

    RECT rc{};
    GetClientRect(hwnd, &rc);
    state.width = static_cast<std::uint32_t>(std::max<LONG>(1, rc.right - rc.left));
    state.height = static_cast<std::uint32_t>(std::max<LONG>(1, rc.bottom - rc.top));
    if (!app.renderer().attachSurface(sdk::Win32Surface{hwnd, state.width, state.height})) {
        DestroyWindow(hwnd);
        return 1;
    }

    MSG msg{};
    bool running = true;
    while (running) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running) break;

        if (state.dirty) {
            if (const auto dl = app.buildFrame(static_cast<double>(state.width), static_cast<double>(state.height)); dl) {
                (void)app.renderer().presentSurface(*dl, {24, 26, 31, 255}, {1.0}, false);
            }
            state.dirty = false;
        }
        Sleep(8);
    }

    (void)app.renderer().detachSurface();
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    bool verify = false;
    bool use_warp = false;
    fs::path project_root = fs::current_path();
    std::string build_cmd = "cmake --version";

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--verify") verify = true;
        else if (arg == "--warp") use_warp = true;
        else if (arg == "--build-cmd" && i + 1 < argc) build_cmd = argv[++i];
        else project_root = fs::path(std::string(arg));
    }

    if (verify) return runOffscreenVerification(use_warp);
    return runInteractiveWindow(use_warp, project_root, build_cmd);
}
