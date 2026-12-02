#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <windowsx.h>
#include <psapi.h>

#include <graphics-ui/core/build_pipeline.hpp>
#include <graphics-ui/core/component_tree.hpp>
#include <graphics-ui/core/debugger_dap.hpp>
#include <graphics-ui/core/designer_engine.hpp>
#include <graphics-ui/core/ide_workspace.hpp>
#include <graphics-ui/core/language_service.hpp>
#include <graphics-ui/core/layout.hpp>
#include <graphics-ui/core/profiler.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/syntax.hpp>
#include <graphics-ui/core/terminal_git.hpp>
#include <graphics-ui/core/text_document.hpp>
#include <graphics-ui/core/workspace_index.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {

using namespace graphics_ui;
namespace fs = std::filesystem;

constexpr core::FontId kUiFont = 1;
constexpr core::FontId kMonoFont = 2;

enum class BottomPanelTab : std::uint8_t {
    output,
    search,
    git,
    profiler,
    debugger,
    lsp,
};

struct Palette {
    core::RenderColor bg{24, 26, 31, 255};
    core::RenderColor toolbar{32, 35, 42, 255};
    core::RenderColor sidebar{28, 31, 38, 255};
    core::RenderColor editor_bg{20, 22, 27, 255};
    core::RenderColor active_line_bg{32, 37, 48, 255};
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

std::string quoteArg(std::string_view s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"') out += "\\\"";
        else out.push_back(c);
    }
    out += "\"";
    return out;
}

struct EditorViewState {
    std::size_t cursor_byte{};
    std::size_t scroll_line{};
};

std::optional<std::uint64_t> queryProcessWorkingSetBytes() noexcept {
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return static_cast<std::uint64_t>(pmc.WorkingSetSize);
    }
    return std::nullopt;
}

struct HitRegion {
    core::LayoutRect rect;
    std::string kind;   // "button", "file", "tab", "bottom_tab", "search_hit", "git_stage", "git_unstage", "editor_line"
    std::string target;
    std::size_t line_hint{};
};

std::string pathToFileUri(const fs::path& p) {
    std::error_code ec;
    const fs::path abs = fs::weakly_canonical(p, ec);
    std::string s = (ec ? p : abs).generic_string();
    if (!s.empty() && s[0] != '/') s = "/" + s;
    std::string out = "file://";
    for (char c : s) {
        if (c == ' ') out += "%20";
        else out.push_back(c);
    }
    return out;
}

std::optional<fs::path> findToolScript(std::string_view tool_filename) {
    std::error_code ec;
    const std::array<fs::path, 3> bases{
        fs::current_path(ec),
        fs::current_path(ec).parent_path(),
        fs::current_path(ec).parent_path().parent_path(),
    };
    for (const auto& base : bases) {
        if (base.empty()) continue;
        const fs::path cand = base / "tools" / fs::path(tool_filename);
        if (fs::is_regular_file(cand, ec)) return cand;
    }
    char exe_buf[MAX_PATH]{};
    if (GetModuleFileNameA(nullptr, exe_buf, MAX_PATH) > 0) {
        fs::path dir = fs::path(exe_buf).parent_path();
        for (int i = 0; i < 4 && !dir.empty(); ++i) {
            const fs::path cand = dir / "tools" / fs::path(tool_filename);
            if (fs::is_regular_file(cand, ec)) return cand;
            dir = dir.parent_path();
        }
    }
    return std::nullopt;
}

std::optional<fs::path> findGxmlLspScript() { return findToolScript("gxml_lsp.py"); }
std::optional<fs::path> findGxmlcScript() { return findToolScript("gxmlc.py"); }
std::optional<fs::path> findDapAdapterScript() { return findToolScript("dap_adapter.py"); }

std::optional<fs::path> findClangdExecutable() {
    char found[MAX_PATH]{};
    if (SearchPathA(nullptr, "clangd.exe", nullptr, MAX_PATH, found, nullptr) > 0) {
        return fs::path(found);
    }
    std::error_code ec;
    char local_app[MAX_PATH]{};
    if (GetEnvironmentVariableA("LOCALAPPDATA", local_app, MAX_PATH) > 0) {
        const fs::path base(local_app);
        const std::array<fs::path, 2> clion_cands{
            base / "Programs" / "CLion" / "bin" / "clang" / "win" / "x64" / "bin" / "clangd.exe",
            base / "Programs" / "CLion" / "bin" / "clang" / "win" / "x64" / "clangd.exe",
        };
        for (const auto& c : clion_cands) {
            if (fs::is_regular_file(c, ec)) return c;
        }
    }
    const fs::path llvm_cand = R"(C:\Program Files\LLVM\bin\clangd.exe)";
    if (fs::is_regular_file(llvm_cand, ec)) return llvm_cand;
    return std::nullopt;
}

// Win32 익명 파이프 기반 실제 외부 LSP 프로세스(gxml_lsp.py / clangd) 브리지
class LspProcessBridge {
public:
    ~LspProcessBridge() { close(); }

    bool start(const std::string& command_line, const fs::path& cwd, std::string_view root_uri) {
        close();
        auto sess = core::LspClientSession::create();
        if (!sess) return false;
        session_ = std::move(*sess);

        SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE child_stdin_r = nullptr, child_stdin_w = nullptr;
        HANDLE child_stdout_r = nullptr, child_stdout_w = nullptr;
        if (!CreatePipe(&child_stdin_r, &child_stdin_w, &sa, 0) ||
            !CreatePipe(&child_stdout_r, &child_stdout_w, &sa, 0)) {
            if (child_stdin_r) CloseHandle(child_stdin_r);
            if (child_stdin_w) CloseHandle(child_stdin_w);
            if (child_stdout_r) CloseHandle(child_stdout_r);
            if (child_stdout_w) CloseHandle(child_stdout_w);
            return false;
        }
        SetHandleInformation(child_stdin_w, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(child_stdout_r, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOA si{};
        si.cb = sizeof(STARTUPINFOA);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdInput = child_stdin_r;
        si.hStdOutput = child_stdout_w;
        si.hStdError = GetStdHandle(STD_ERROR_HANDLE);

        PROCESS_INFORMATION pi{};
        std::string mutable_cmd = command_line;
        const std::string cwd_str = cwd.string();
        const BOOL ok = CreateProcessA(
            nullptr, mutable_cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
            nullptr, cwd_str.c_str(), &si, &pi);

        CloseHandle(child_stdin_r);
        CloseHandle(child_stdout_w);
        if (!ok) {
            CloseHandle(child_stdin_w);
            CloseHandle(child_stdout_r);
            return false;
        }
        CloseHandle(pi.hThread);
        process_ = pi.hProcess;
        stdin_w_ = child_stdin_w;
        stdout_r_ = child_stdout_r;

        if (!session_->initialize(root_uri, "GraphicsUI-NativeIDE")) {
            close();
            return false;
        }
        if (!flushOutgoing()) {
            close();
            return false;
        }
        return waitForEvent([&](const core::LspEvent& ev) {
            if (const auto* init = std::get_if<core::LspServerInitialized>(&ev)) {
                server_name_ = init->server_name;
                return true;
            }
            return false;
        }, 5000);
    }

    bool flushOutgoing() {
        if (!session_ || !stdin_w_) return false;
        const std::string data = session_->takeOutgoing();
        if (data.empty()) return true;
        std::size_t written_total = 0;
        while (written_total < data.size()) {
            DWORD written = 0;
            if (!WriteFile(stdin_w_, data.data() + written_total,
                           static_cast<DWORD>(data.size() - written_total), &written, nullptr) || written == 0) {
                return false;
            }
            written_total += written;
        }
        return true;
    }

    template<class Pred>
    bool waitForEvent(Pred&& predicate, std::uint64_t timeout_ms) {
        if (!session_ || !stdout_r_) return false;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
        std::array<char, 4096> buf{};
        while (std::chrono::steady_clock::now() < deadline) {
            DWORD avail = 0;
            if (!PeekNamedPipe(stdout_r_, nullptr, 0, nullptr, &avail, nullptr)) break;
            if (avail > 0) {
                DWORD to_read = std::min<DWORD>(avail, static_cast<DWORD>(buf.size()));
                DWORD got = 0;
                if (!ReadFile(stdout_r_, buf.data(), to_read, &got, nullptr) || got == 0) break;
                auto events = session_->feedIncoming(std::span<const char>(buf.data(), got));
                if (!events) return false;
                for (const auto& ev : *events) {
                    if (predicate(ev)) return true;
                }
                if (!flushOutgoing()) return false;
            } else {
                Sleep(10);
            }
        }
        return false;
    }

    void close() {
        if (session_ && process_) {
            (void)session_->shutdown();
            (void)flushOutgoing();
            (void)session_->exit();
            (void)flushOutgoing();
        }
        if (stdin_w_) { CloseHandle(stdin_w_); stdin_w_ = nullptr; }
        if (process_) {
            if (WaitForSingleObject(process_, 800) != WAIT_OBJECT_0) {
                TerminateProcess(process_, 0);
            }
            CloseHandle(process_);
            process_ = nullptr;
        }
        if (stdout_r_) { CloseHandle(stdout_r_); stdout_r_ = nullptr; }
        session_.reset();
    }

    core::LspClientSession* session() noexcept { return session_.get(); }
    const std::string& serverName() const noexcept { return server_name_; }

private:
    std::unique_ptr<core::LspClientSession> session_;
    HANDLE process_{nullptr};
    HANDLE stdin_w_{nullptr};
    HANDLE stdout_r_{nullptr};
    std::string server_name_;
};

// Win32 익명 파이프 + Core DapFrameDecoder 기반 실제 외부 DAP 어댑터(lldb / fake) 브리지
class DapProcessBridge {
public:
    ~DapProcessBridge() { close(); }

    bool start(const std::string& command_line, const fs::path& cwd) {
        close();
        SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE child_stdin_r = nullptr, child_stdin_w = nullptr;
        HANDLE child_stdout_r = nullptr, child_stdout_w = nullptr;
        if (!CreatePipe(&child_stdin_r, &child_stdin_w, &sa, 0) ||
            !CreatePipe(&child_stdout_r, &child_stdout_w, &sa, 0)) {
            if (child_stdin_r) CloseHandle(child_stdin_r);
            if (child_stdin_w) CloseHandle(child_stdin_w);
            if (child_stdout_r) CloseHandle(child_stdout_r);
            if (child_stdout_w) CloseHandle(child_stdout_w);
            return false;
        }
        SetHandleInformation(child_stdin_w, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(child_stdout_r, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOA si{};
        si.cb = sizeof(STARTUPINFOA);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdInput = child_stdin_r;
        si.hStdOutput = child_stdout_w;
        si.hStdError = GetStdHandle(STD_ERROR_HANDLE);

        PROCESS_INFORMATION pi{};
        std::string mutable_cmd = command_line;
        const std::string cwd_str = cwd.string();
        const BOOL ok = CreateProcessA(
            nullptr, mutable_cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
            nullptr, cwd_str.c_str(), &si, &pi);

        CloseHandle(child_stdin_r);
        CloseHandle(child_stdout_w);
        if (!ok) {
            CloseHandle(child_stdin_w);
            CloseHandle(child_stdout_r);
            return false;
        }
        CloseHandle(pi.hThread);
        process_ = pi.hProcess;
        stdin_w_ = child_stdin_w;
        stdout_r_ = child_stdout_r;
        decoder_.reset();
        seq_ = 0;
        return true;
    }

    std::uint64_t sendRequest(std::string_view command, std::string_view arguments_json = "{}") {
        if (!stdin_w_) return 0;
        const std::uint64_t id = ++seq_;
        const std::string json = "{\"seq\":" + std::to_string(id) + ",\"type\":\"request\",\"command\":\"" +
                                 std::string(command) + "\",\"arguments\":" + std::string(arguments_json) + "}";
        const std::string frame = core::encodeDapFrame(json);
        std::size_t written_total = 0;
        while (written_total < frame.size()) {
            DWORD written = 0;
            if (!WriteFile(stdin_w_, frame.data() + written_total,
                           static_cast<DWORD>(frame.size() - written_total), &written, nullptr) || written == 0) {
                return 0;
            }
            written_total += written;
        }
        return id;
    }

    template<class Pred>
    std::optional<std::string> waitMessage(Pred&& predicate, std::uint64_t timeout_ms) {
        if (!stdout_r_) return std::nullopt;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
        std::array<char, 4096> buf{};
        while (std::chrono::steady_clock::now() < deadline) {
            DWORD avail = 0;
            if (!PeekNamedPipe(stdout_r_, nullptr, 0, nullptr, &avail, nullptr)) break;
            if (avail > 0) {
                DWORD to_read = std::min<DWORD>(avail, static_cast<DWORD>(buf.size()));
                DWORD got = 0;
                if (!ReadFile(stdout_r_, buf.data(), to_read, &got, nullptr) || got == 0) break;
                auto frames = decoder_.feed(std::string_view(buf.data(), got));
                if (!frames) return std::nullopt;
                for (const auto& msg : *frames) {
                    if (predicate(msg)) return msg;
                }
            } else {
                Sleep(10);
            }
        }
        return std::nullopt;
    }

    void close() {
        if (stdin_w_) { CloseHandle(stdin_w_); stdin_w_ = nullptr; }
        if (process_) {
            if (WaitForSingleObject(process_, 1200) != WAIT_OBJECT_0) {
                TerminateProcess(process_, 0);
            }
            CloseHandle(process_);
            process_ = nullptr;
        }
        if (stdout_r_) { CloseHandle(stdout_r_); stdout_r_ = nullptr; }
        decoder_.reset();
    }

private:
    core::DapFrameDecoder decoder_;
    HANDLE process_{nullptr};
    HANDLE stdin_w_{nullptr};
    HANDLE stdout_r_{nullptr};
    std::uint64_t seq_{0};
};

std::string jsonEscape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else out.push_back(c);
    }
    return out;
}

class NativeIdeApp {
public:
    bool init(bool use_warp, bool presentation_mode, const fs::path& project_root, std::string build_cmd) {
        project_root_ = fs::absolute(project_root);
        build_command_ = build_cmd.empty() ? "cmake --version" : std::move(build_cmd);

        auto sh = core::IdeWorkspaceShell::create();
        auto idx = core::WorkspaceIndex::create();
        auto bp = core::BuildPipelineModel::create();
        auto git = core::GitWorkspaceModel::create();
        auto prof = core::ProfilerSessionModel::create();
        auto dbg = core::DebugSessionModel::create();
        auto dsg = core::DesignerEngine::create();
        if (!sh || !idx || !bp || !git || !prof || !dbg || !dsg) return false;
        shell_ = std::move(*sh);
        index_ = std::move(*idx);
        build_ = std::move(*bp);
        git_ = std::move(*git);
        profiler_ = std::move(*prof);
        debugger_ = std::move(*dbg);
        designer_ = std::move(*dsg);
        (void)debugger_->addWatch("active_frame");

        core::BuildPreset preset;
        preset.name = "win-release";
        preset.display_name = "Windows Release";
        preset.generator = "Ninja";
        preset.binary_dir = "out/build";
        preset.build_type = "Release";
        preset.enable_aot = true;
        if (!build_->loadPresets({preset})) return false;

        if (!openDiskProject(project_root_)) return false;
        refreshGitStatus();

        sdk::Options opts;
        (void)presentation_mode;
        opts.backend = sdk::Backend::d3d12;
        opts.adapter_class = use_warp ? sdk::AdapterClass::software : sdk::AdapterClass::hardware;
        // SdkRenderer는 offscreen 옵션으로 생성한 뒤 attachSurface()로 Win32 SwapChain을 연결한다.
        opts.surface = sdk::SurfaceKind::offscreen;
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

    EditorViewState& viewState(core::TabId tab_id) {
        return view_states_[tab_id];
    }

    bool openFileTab(std::string_view rel_path, std::optional<std::size_t> goto_line_0based = std::nullopt) {
        const fs::path full = project_root_ / fs::path(std::string(rel_path));
        const auto content = readTextFile(full);
        if (!content) return false;
        const auto tab = shell_->openDocument(rel_path, *content);
        if (!tab) return false;
        auto& vs = viewState(*tab);
        if (goto_line_0based) {
            moveCursorToLine(*tab, *goto_line_0based);
        } else if (vs.cursor_byte > content->size()) {
            vs.cursor_byte = content->size();
        }
        status_note_ = "Opened " + std::string(rel_path);
        return true;
    }

    void moveCursorToLine(core::TabId tab_id, std::size_t line_0based) {
        const auto text = shell_->documentText(tab_id);
        if (!text) return;
        std::size_t cur_line = 0;
        std::size_t pos = 0;
        while (pos < text->size() && cur_line < line_0based) {
            if ((*text)[pos] == '\n') ++cur_line;
            ++pos;
        }
        auto& vs = viewState(tab_id);
        vs.cursor_byte = pos;
        if (line_0based < vs.scroll_line) vs.scroll_line = line_0based;
        else if (line_0based > vs.scroll_line + 15) vs.scroll_line = line_0based - 5;
    }

    void moveCursorLeft() {
        const auto active = shell_->activeDocument();
        if (!active || !*active) return;
        const auto text = shell_->documentText(**active);
        if (!text) return;
        auto& vs = viewState(**active);
        if (vs.cursor_byte == 0) return;
        --vs.cursor_byte;
        while (vs.cursor_byte > 0 && (static_cast<unsigned char>((*text)[vs.cursor_byte]) & 0xC0u) == 0x80u) {
            --vs.cursor_byte;
        }
    }

    void moveCursorRight() {
        const auto active = shell_->activeDocument();
        if (!active || !*active) return;
        const auto text = shell_->documentText(**active);
        if (!text) return;
        auto& vs = viewState(**active);
        if (vs.cursor_byte >= text->size()) return;
        ++vs.cursor_byte;
        while (vs.cursor_byte < text->size() && (static_cast<unsigned char>((*text)[vs.cursor_byte]) & 0xC0u) == 0x80u) {
            ++vs.cursor_byte;
        }
    }

    void moveCursorVertical(int delta) {
        const auto active = shell_->activeDocument();
        if (!active || !*active) return;
        const auto text = shell_->documentText(**active);
        if (!text) return;
        auto& vs = viewState(**active);
        const std::size_t cur_line = static_cast<std::size_t>(
            std::count(text->begin(), text->begin() + static_cast<std::ptrdiff_t>(std::min(vs.cursor_byte, text->size())), '\n'));
        const std::size_t target = (delta < 0 && cur_line < static_cast<std::size_t>(-delta))
                                       ? 0
                                       : static_cast<std::size_t>(static_cast<std::ptrdiff_t>(cur_line) + delta);
        moveCursorToLine(**active, target);
    }

    void scrollActiveEditor(int delta_lines) {
        const auto active = shell_->activeDocument();
        if (!active || !*active) return;
        auto& vs = viewState(**active);
        if (delta_lines < 0 && vs.scroll_line < static_cast<std::size_t>(-delta_lines)) {
            vs.scroll_line = 0;
        } else {
            vs.scroll_line = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(vs.scroll_line) + delta_lines);
        }
    }

    bool insertTextAtCursor(std::string_view utf8_text) {
        const auto active = shell_->activeDocument();
        if (!active || !*active) return false;
        const auto info = shell_->documentInfo(**active);
        const auto text = shell_->documentText(**active);
        if (!info || !text) return false;
        auto& vs = viewState(**active);
        const std::size_t pos = std::min(vs.cursor_byte, text->size());
        const auto edited = shell_->editDocument(
            **active, info->revision, core::TextDocumentEdit{pos, pos, std::string(utf8_text)});
        if (!edited) return false;
        vs.cursor_byte = pos + utf8_text.size();
        status_note_ = "Edited " + info->path + " (rev " + std::to_string(edited->revision) + ")";
        return true;
    }

    bool backspaceAtCursor() {
        const auto active = shell_->activeDocument();
        if (!active || !*active) return false;
        const auto info = shell_->documentInfo(**active);
        const auto text = shell_->documentText(**active);
        if (!info || !text) return false;
        auto& vs = viewState(**active);
        const std::size_t end = std::min(vs.cursor_byte, text->size());
        if (end == 0) return false;
        std::size_t start = end - 1;
        while (start > 0 && (static_cast<unsigned char>((*text)[start]) & 0xC0u) == 0x80u) --start;
        const auto edited = shell_->editDocument(
            **active, info->revision, core::TextDocumentEdit{start, end, ""});
        if (!edited) return false;
        vs.cursor_byte = start;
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
            (void)index_->upsertFile(rel, utf8);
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

    bool runWorkspaceSearch(std::string_view query) {
        search_query_ = std::string(query);
        bottom_tab_ = BottomPanelTab::search;
        search_hits_.clear();
        if (search_query_.empty()) return true;
        const auto res = index_->search(core::WorkspaceSearchQuery{search_query_, false, false, 64});
        if (!res) return false;
        search_hits_ = res->hits;
        status_note_ = "Search \"" + search_query_ + "\": " + std::to_string(search_hits_.size()) + " hits";
        return true;
    }

    bool runBuildCommand() {
        bottom_tab_ = BottomPanelTab::output;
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

    bool stagePathExplicit(std::string_view rel_path) {
        const auto prop = git_->proposeStage(git_->statusRevision(), {std::string(rel_path)});
        if (!prop) return false;
        const ProcessResult proc = runWindowsCommand("git add -- " + quoteArg(rel_path), project_root_);
        const bool ok = proc.launched && proc.exit_code == 0;
        (void)git_->confirmAction(prop->proposal_id, ok, ok ? ("staged " + std::string(rel_path)) : proc.output);
        refreshGitStatus();
        status_note_ = ok ? ("Git staged: " + std::string(rel_path)) : "Git stage failed";
        return ok;
    }

    bool unstagePathExplicit(std::string_view rel_path) {
        const auto prop = git_->proposeUnstage(git_->statusRevision(), {std::string(rel_path)});
        if (!prop) return false;
        const ProcessResult proc = runWindowsCommand("git reset HEAD -- " + quoteArg(rel_path), project_root_);
        const bool ok = proc.launched && proc.exit_code == 0;
        (void)git_->confirmAction(prop->proposal_id, ok, ok ? ("unstaged " + std::string(rel_path)) : proc.output);
        refreshGitStatus();
        status_note_ = ok ? ("Git unstaged: " + std::string(rel_path)) : "Git unstage failed";
        return ok;
    }

    bool commitStagedExplicit(std::string_view message) {
        const auto prop = git_->proposeCommit(git_->statusRevision(), message);
        if (!prop) return false;
        const ProcessResult proc = runWindowsCommand("git commit -m " + quoteArg(message), project_root_);
        const bool ok = proc.launched && proc.exit_code == 0;
        (void)git_->confirmAction(prop->proposal_id, ok, ok ? "committed" : proc.output);
        refreshGitStatus();
        status_note_ = ok ? "Git commit succeeded" : "Git commit failed";
        return ok;
    }

    void setBottomTab(BottomPanelTab tab) noexcept { bottom_tab_ = tab; }
    void setSearchInputActive(bool active) noexcept { search_input_active_ = active; }
    bool searchInputActive() const noexcept { return search_input_active_; }
    const std::string& searchQuery() const noexcept { return search_query_; }

    bool startProfilerCapture() {
        const auto& sel = renderer_->selection();
        core::ProfilerProvenance prov{
            sel.route == sdk::Route::d3d12 ? "D3D12" : "Mock",
            sel.adapter ? sel.adapter->name : "Unknown",
            "ide_interactive",
            false, // GPU 타임스탬프 쿼리를 명시적으로 측정할 때만 true
            true,
        };
        const auto cap = profiler_->startCapture(std::move(prov));
        if (!cap) return false;
        active_capture_id_ = *cap;
        profiler_frame_seq_ = 0;
        status_note_ = "Profiler capturing (id " + std::to_string(*cap) + ")";
        return true;
    }

    void recordProfilerFrame(double cpu_layout_paint_us, double cpu_submit_us) {
        if (!active_capture_id_ || profiler_->state() != core::ProfilerState::capturing) return;
        core::ProfilerFrameSample sample;
        sample.frame_index = ++profiler_frame_seq_;
        sample.cpu_layout_us = cpu_layout_paint_us * 0.5;
        sample.cpu_paint_us = cpu_layout_paint_us * 0.5;
        sample.cpu_submit_us = cpu_submit_us;
        sample.wait_fence_us = 0.0;
        sample.gpu_pass_us = std::nullopt;
        sample.instrumentation_overhead_us = 1.5;
        sample.core_pmr_live_bytes = index_->fileCount() * 1024u;
        sample.process_working_set_bytes = queryProcessWorkingSetBytes();
        (void)profiler_->recordFrame(*active_capture_id_, sample);
        if (const auto rep = profiler_->computeReport(); rep) last_profile_report_ = *rep;
    }

    bool stopProfilerCapture() {
        if (!active_capture_id_) return false;
        const auto rep = profiler_->stopCapture(*active_capture_id_);
        active_capture_id_.reset();
        if (!rep) return false;
        last_profile_report_ = *rep;
        status_note_ = "Profiler stopped (" + std::to_string(rep->frame_count) + " frames)";
        return true;
    }

    bool toggleBreakpointAtCursor() {
        const auto active = shell_->activeDocument();
        if (!active || !*active) return false;
        const auto info = shell_->documentInfo(**active);
        const auto text = shell_->documentText(**active);
        if (!info || !text) return false;
        const auto& vs = viewState(**active);
        const std::size_t line_1based = 1u + static_cast<std::size_t>(
            std::count(text->begin(), text->begin() + static_cast<std::ptrdiff_t>(std::min(vs.cursor_byte, text->size())), '\n'));
        for (const auto& bp : debugger_->breakpoints()) {
            if (bp.file == info->path && bp.line == line_1based) {
                if (debugger_->removeBreakpoint(bp.id)) {
                    status_note_ = "Removed breakpoint " + info->path + ":" + std::to_string(line_1based);
                    return true;
                }
                return false;
            }
        }
        const auto bp = debugger_->addBreakpoint(info->path, line_1based);
        if (!bp) return false;
        status_note_ = "Added breakpoint " + info->path + ":" + std::to_string(line_1based);
        return true;
    }

    bool launchDebugSession() {
        bottom_tab_ = BottomPanelTab::debugger;
        const auto sid = debugger_->beginLaunch("lldb-dap", (project_root_ / "sample.exe").generic_string(), {});
        if (!sid) return false;
        active_debug_sid_ = *sid;
        if (!debugger_->completeInitialize(*sid)) return false;
        std::string bp_file = "src/main.cpp";
        std::size_t bp_line = 1;
        if (!debugger_->breakpoints().empty()) {
            const auto& bp = debugger_->breakpoints().front();
            (void)debugger_->setBreakpointVerified(*sid, bp.id, true, bp.line);
            bp_file = bp.file;
            bp_line = bp.line;
        }
        const auto frames = debugger_->takeOutboundFrames(*sid);
        if (frames) dap_outbound_count_ += frames->size();
        const auto gen = debugger_->reportStopped(
            *sid, 1, "breakpoint", {core::DebugStackFrame{1, "main", bp_file, bp_line, 1}});
        if (!gen) return false;
        if (!debugger_->watches().empty()) {
            (void)debugger_->updateWatchValue(*sid, *gen, debugger_->watches().front().id, "1", "int");
        }
        status_note_ = "Debugger paused at " + bp_file + ":" + std::to_string(bp_line);
        return true;
    }

    bool stepOverDebug() {
        if (!active_debug_sid_) return false;
        const auto gen = debugger_->summary().stop_generation;
        if (!debugger_->requestStep(*active_debug_sid_, gen, core::DebugStepKind::step_over)) return false;
        const auto frames = debugger_->takeOutboundFrames(*active_debug_sid_);
        if (frames) dap_outbound_count_ += frames->size();
        const std::size_t next_line = debugger_->breakpoints().empty() ? 2u : (debugger_->breakpoints().front().line + 1u);
        const auto gen2 = debugger_->reportStopped(
            *active_debug_sid_, 1, "step", {core::DebugStackFrame{2, "main", "src/main.cpp", next_line, 1}});
        if (!gen2) return false;
        status_note_ = "Debugger stepped to line " + std::to_string(next_line);
        return true;
    }

    bool terminateDebugSession() {
        if (!active_debug_sid_) return false;
        if (!debugger_->requestTerminate(*active_debug_sid_)) return false;
        const auto frames = debugger_->takeOutboundFrames(*active_debug_sid_);
        if (frames) dap_outbound_count_ += frames->size();
        const auto fin = debugger_->finishSession(*active_debug_sid_, 0);
        active_debug_sid_.reset();
        if (!fin) return false;
        status_note_ = "Debugger terminated (exit 0)";
        return true;
    }

    bool syncDesignerFromActiveTab() {
        const auto active = shell_->activeDocument();
        if (!active || !*active) return false;
        const auto info = shell_->documentInfo(**active);
        const auto text = shell_->documentText(**active);
        if (!info || !text || info->language != core::IdeDocumentLanguage::gxml) return false;
        if (!designer_->loadDocument(*text, "")) return false;
        if (!designer_->nodes().empty() && designer_->selectedIds().empty()) {
            (void)designer_->selectNodes({designer_->nodes().back().id});
        }
        return true;
    }

    void setDesignerSplit(bool enabled) {
        designer_split_ = enabled;
        if (enabled) {
            (void)syncDesignerFromActiveTab();
            status_note_ = "Designer Split View ON";
        } else {
            status_note_ = "Designer Split View OFF";
        }
    }

    bool insertDesignerButtonInIde(std::string_view label) {
        if (!syncDesignerFromActiveTab()) return false;
        const auto active = shell_->activeDocument();
        if (!active || !*active) return false;
        const auto info = shell_->documentInfo(**active);
        const auto orig = shell_->documentText(**active);
        if (!info || !orig) return false;

        const auto* root = designer_->findNode("root");
        if (!root) return false;
        const std::size_t close_pos = designer_->gxmlSource().rfind("</" + root->tag + ">");
        if (close_pos == std::string::npos) return false;
        const std::string new_id = "ide-btn-" + std::to_string(++designer_widget_seq_);
        const std::string snippet =
            "  <Button id=\"" + new_id + "\" text=\"" + std::string(label) + "\" />\n";
        const auto tx = designer_->applyPatches(
            designer_->revision(),
            {core::DesignerTextPatch{core::DesignerSourceKind::gxml, close_pos, close_pos, snippet}});
        if (!tx) return false;
        (void)designer_->selectNodes({new_id});

        // IDE의 실제 열린 GXML 문서 탭에 동기화(dirty 상태 반영)
        const auto edited = shell_->editDocument(
            **active,
            info->revision,
            core::TextDocumentEdit{0, orig->size(), designer_->gxmlSource()});
        if (!edited) return false;
        status_note_ = "Designer inserted #" + new_id + " -> synced to " + info->path;
        return true;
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
        const double sidebar_w = std::min(260.0, width * 0.24);
        const double output_h = std::min(210.0, height * 0.30);
        const double main_y = toolbar_h;
        const double main_h = std::max(120.0, height - toolbar_h - status_h);
        const double editor_x = sidebar_w;
        const double editor_w = std::max(240.0, width - sidebar_w);
        const double editor_h = std::max(140.0, main_h - output_h);
        const double tab_h = 30.0;

        // 1. 배경 및 상단 툴바
        draws.push_back(core::FillRect{{0, 0, width, height}, pal.bg});
        draws.push_back(core::FillRect{{0, 0, width, toolbar_h}, pal.toolbar});
        draws.push_back(core::FillRect{{0, toolbar_h - 1, width, 1}, pal.border});

        const std::string title =
            "GraphicsUI Native IDE - " + (shell_->activeProject() ? shell_->activeProject()->name : "Start");
        draws.push_back(core::DrawText{{12, 9, 400, 22}, kUiFont, 14.0, title, pal.text_primary});

        auto add_button = [&](double x, double w, std::string_view label, std::string_view action) {
            core::LayoutRect r{x, 6, w, 26};
            draws.push_back(core::FillRect{r, pal.button_bg});
            draws.push_back(core::DrawText{{x + 10, 10, w - 16, 20}, kUiFont, 12.0, std::string(label), pal.text_primary});
            hit_regions_.push_back(HitRegion{r, "button", std::string(action), 0});
        };
        add_button(width - 556.0, 114.0, designer_split_ ? "Designer: ON" : "Designer Split", "toggle_designer");
        add_button(width - 434.0, 96.0, "Save (Ctrl+S)", "save");
        add_button(width - 330.0, 96.0, "Build (F7)", "build");
        add_button(width - 226.0, 104.0, "Search (Ctrl+F)", "search_mode");
        add_button(width - 114.0, 102.0, "Git Refresh", "git");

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
            if (files[i].path == active_path) draws.push_back(core::FillRect{row, pal.tab_active});
            draws.push_back(core::DrawText{{12, fy + 2, sidebar_w - 24, 18}, kUiFont, 12.0, files[i].path, pal.text_primary});
            hit_regions_.push_back(HitRegion{row, "file", files[i].path, 0});
            fy += 22.0;
        }

        // 3. 중앙 문서 탭 바 + 커서/스크롤/구문 강조 코드 에디터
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
                hit_regions_.push_back(HitRegion{tr, "tab", std::to_string(t.tab_id), 0});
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
                auto& vs = viewState(**active_tab);
                const std::size_t clamped_cur = std::min(vs.cursor_byte, text->size());
                const std::size_t cur_line = static_cast<std::size_t>(
                    std::count(text->begin(), text->begin() + static_cast<std::ptrdiff_t>(clamped_cur), '\n'));
                std::size_t line_start = clamped_cur;
                while (line_start > 0 && (*text)[line_start - 1] != '\n') --line_start;
                const std::size_t cur_col = clamped_cur - line_start;

                auto doc = core::TextDocument::create(*text);
                auto hl = core::SyntaxHighlighter::create(toSyntaxLanguage(info->language));
                if (doc && hl && (*hl)->sync(**doc)) {
                    const std::size_t line_count = (*doc)->lineCount();
                    const std::size_t vis_lines = static_cast<std::size_t>(std::max(1.0, (code_h - 12.0) / 19.0));
                    const std::size_t start_ln = std::min(vs.scroll_line, line_count > 0 ? line_count - 1 : 0);
                    double ly = code_y + 8.0;
                    for (std::size_t ln = start_ln; ln < line_count && ln < start_ln + vis_lines; ++ln) {
                        const core::LayoutRect line_row{editor_x, ly - 1.0, editor_w, 19.0};
                        if (ln == cur_line) {
                            draws.push_back(core::FillRect{line_row, pal.active_line_bg});
                            // 세로 커서 바 렌더링
                            const double caret_x = editor_x + 56.0 + static_cast<double>(cur_col) * 7.2;
                            draws.push_back(core::FillRect{{std::min(caret_x, width - 8.0), ly, 2.0, 17.0}, pal.accent});
                        }
                        hit_regions_.push_back(HitRegion{line_row, "editor_line", std::to_string(**active_tab), ln});
                        for (const auto& bp : debugger_->breakpoints()) {
                            if (bp.file == info->path && bp.line == ln + 1) {
                                draws.push_back(core::FillRect{{editor_x + 2, ly + 4, 8, 8}, pal.text_error});
                                break;
                            }
                        }
                        draws.push_back(core::DrawText{
                            {editor_x + 12, ly, 38, 18}, kMonoFont, 12.5, std::to_string(ln + 1), pal.text_muted});
                        const auto line_text = (*doc)->lineText(ln);
                        const auto spans = (*hl)->lineSpans((*doc)->revision(), ln);
                        if (line_text && !line_text->empty()) {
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

        // 3.5. 내장 Visual Designer Split Preview (활성 .gxml 탭과 양방향 동기화)
        if (designer_split_) {
            const double dsg_w = std::max(260.0, editor_w * 0.44);
            const double dsg_x = editor_x + editor_w - dsg_w;
            draws.push_back(core::FillRect{{dsg_x, code_y, dsg_w, code_h}, {18, 20, 26, 255}});
            draws.push_back(core::FillRect{{dsg_x, code_y, 1.0, code_h}, pal.border});
            draws.push_back(core::DrawText{{dsg_x + 10, code_y + 8, dsg_w - 110, 18}, kUiFont, 12.0, "EMBEDDED DESIGNER", pal.accent});

            const core::LayoutRect add_btn_r{dsg_x + dsg_w - 96.0, code_y + 4.0, 86.0, 22.0};
            draws.push_back(core::FillRect{add_btn_r, pal.button_bg});
            draws.push_back(core::DrawText{{add_btn_r.x + 10, add_btn_r.y + 3, 70, 16}, kUiFont, 11.5, "+ Button", pal.text_primary});
            hit_regions_.push_back(HitRegion{add_btn_r, "button", "dsg_add_btn", 0});

            const std::string sel_id = designer_->selectedIds().empty() ? std::string() : designer_->selectedIds().front();
            double wy = code_y + 36.0;
            for (const auto& n : designer_->nodes()) {
                if (n.id == "root") continue;
                const core::LayoutRect wr{dsg_x + 16.0, wy, std::max(120.0, dsg_w - 32.0), 34.0};
                draws.push_back(core::FillRect{wr, n.tag == "Button" ? core::RenderColor{37, 99, 235, 255} : core::RenderColor{40, 45, 56, 255}});
                if (n.id == sel_id) {
                    draws.push_back(core::FillRect{{wr.x - 2, wr.y - 2, wr.width + 4, 2}, pal.accent});
                    draws.push_back(core::FillRect{{wr.x - 2, wr.y + wr.height, wr.width + 4, 2}, pal.accent});
                }
                draws.push_back(core::DrawText{{wr.x + 10, wr.y + 8, wr.width - 20, 18}, kUiFont, 12.5, "<" + n.tag + "> #" + n.id, {255, 255, 255, 255}});
                hit_regions_.push_back(HitRegion{wr, "dsg_node", n.id, 0});
                wy += 44.0;
            }
        }

        // 4. 하단 5탭 패널 (Output / Search / Git / Profiler / Debugger)
        const double out_y = main_y + editor_h;
        draws.push_back(core::FillRect{{editor_x, out_y, editor_w, output_h}, pal.output_bg});
        draws.push_back(core::FillRect{{editor_x, out_y, editor_w, 1}, pal.border});
        draws.push_back(core::FillRect{{editor_x, out_y + 1, editor_w, 26}, pal.toolbar});

        auto add_btab = [&](double x, double w, std::string_view label, BottomPanelTab tab, std::string_view tag) {
            core::LayoutRect r{x, out_y + 2, w, 24};
            if (bottom_tab_ == tab) {
                draws.push_back(core::FillRect{r, pal.tab_active});
                draws.push_back(core::FillRect{{x, out_y + 24, w, 2}, pal.accent});
            }
            draws.push_back(core::DrawText{{x + 10, out_y + 6, w - 16, 18}, kUiFont, 12.0, std::string(label), pal.text_primary});
            hit_regions_.push_back(HitRegion{r, "bottom_tab", std::string(tag), 0});
        };
        add_btab(editor_x + 6.0, 102.0, "Output (" + std::to_string(build_->runCount()) + ")", BottomPanelTab::output, "output");
        add_btab(editor_x + 112.0, 108.0, "Search (" + std::to_string(search_hits_.size()) + ")", BottomPanelTab::search, "search");
        add_btab(editor_x + 224.0, 96.0, "Git (" + std::to_string(git_->entries().size()) + ")", BottomPanelTab::git, "git");
        add_btab(editor_x + 324.0, 106.0, "Profiler", BottomPanelTab::profiler, "profiler");
        add_btab(editor_x + 434.0, 122.0, "Debugger (" + std::to_string(debugger_->breakpoints().size()) + ")", BottomPanelTab::debugger, "debugger");
        add_btab(editor_x + 560.0, 120.0, "LSP (" + std::to_string(lsp_diagnostics_.size()) + ")", BottomPanelTab::lsp, "lsp");

        double py = out_y + 32.0;
        const std::size_t max_rows = static_cast<std::size_t>(std::max(1.0, (output_h - 38.0) / 18.0));
        if (bottom_tab_ == BottomPanelTab::output) {
            const auto& diags = build_->diagnostics();
            std::size_t shown = 0;
            for (const auto& d : diags) {
                if (shown + 2 >= max_rows) break;
                const std::string sev = (d.severity == core::BuildDiagnosticSeverity::error) ? "[ERR] " : "[WARN] ";
                const std::string src = d.mapped_source_file
                    ? (*d.mapped_source_file + ":" + std::to_string(d.mapped_source_line.value_or(d.line)) + " (mapped)")
                    : (d.file + ":" + std::to_string(d.line));
                const std::string line = sev + src + "  " + d.message;
                draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 16}, kMonoFont, 11.5, line,
                                               d.severity == core::BuildDiagnosticSeverity::error ? pal.text_warn : pal.accent});
                py += 18.0;
                ++shown;
            }
            const auto& out_lines = build_->outputLines();
            const std::size_t rem = max_rows > shown ? (max_rows - shown) : 0;
            const std::size_t start = out_lines.size() > rem ? (out_lines.size() - rem) : 0;
            for (std::size_t i = start; i < out_lines.size(); ++i) {
                draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 16}, kMonoFont, 12.0, out_lines[i], pal.text_ok});
                py += 18.0;
            }
        } else if (bottom_tab_ == BottomPanelTab::search) {
            const std::string qlabel =
                (search_input_active_ ? "[Typing Search] Query: " : "Query (Ctrl+F): ") + search_query_;
            draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 18}, kUiFont, 12.0, qlabel, pal.accent});
            py += 20.0;
            for (std::size_t i = 0; i < search_hits_.size() && i + 1 < max_rows; ++i) {
                const auto& h = search_hits_[i];
                const core::LayoutRect hr{editor_x + 8, py, editor_w - 16, 17};
                const std::string line = h.path + ":" + std::to_string(h.line + 1) + "  " + h.line_preview;
                draws.push_back(core::DrawText{{editor_x + 12, py, editor_w - 24, 16}, kMonoFont, 11.5, line, pal.text_primary});
                hit_regions_.push_back(HitRegion{hr, "search_hit", h.path, h.line});
                py += 18.0;
            }
        } else if (bottom_tab_ == BottomPanelTab::git) {
            // Git 패널: 명시적 Stage/Unstage/Commit 버튼
            const core::LayoutRect commit_btn{editor_x + 10, py, 160, 22};
            draws.push_back(core::FillRect{commit_btn, pal.button_bg});
            draws.push_back(core::DrawText{{editor_x + 18, py + 3, 144, 16}, kUiFont, 11.5, "Commit Staged (" + std::to_string(git_->stagedEntries().size()) + ")", pal.text_primary});
            hit_regions_.push_back(HitRegion{commit_btn, "button", "git_commit", 0});
            py += 26.0;
            const auto& entries = git_->entries();
            for (std::size_t i = 0; i < entries.size() && i + 2 < max_rows; ++i) {
                const auto& e = entries[i];
                const std::string tag = e.isStaged() ? "[Staged] " : (e.isUntracked() ? "[New] " : "[Mod] ");
                draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 120, 16}, kMonoFont, 11.5, tag + e.path, e.isStaged() ? pal.text_ok : pal.text_warn});
                const core::LayoutRect act_btn{width - 96.0, py - 1.0, 82.0, 17.0};
                draws.push_back(core::FillRect{act_btn, pal.button_bg});
                draws.push_back(core::DrawText{{width - 88.0, py, 70.0, 15.0}, kUiFont, 11.0, e.isStaged() ? "Unstage" : "Stage", pal.text_primary});
                hit_regions_.push_back(HitRegion{act_btn, e.isStaged() ? "git_unstage" : "git_stage", e.path, 0});
                py += 19.0;
            }
        } else if (bottom_tab_ == BottomPanelTab::profiler) {
            const bool capturing = profiler_->state() == core::ProfilerState::capturing;
            const core::LayoutRect cap_btn{editor_x + 10, py, 140, 22};
            draws.push_back(core::FillRect{cap_btn, pal.button_bg});
            draws.push_back(core::DrawText{{editor_x + 18, py + 3, 124, 16}, kUiFont, 11.5, capturing ? "Stop Capture" : "Start Capture", pal.text_primary});
            hit_regions_.push_back(HitRegion{cap_btn, "button", capturing ? "prof_stop" : "prof_start", 0});
            py += 28.0;
            if (last_profile_report_) {
                const auto& r = *last_profile_report_;
                const std::string prov = "Provenance: " + r.provenance.backend_name + " / " + r.provenance.adapter_name +
                                         " (" + r.provenance.workload_id + ", frames=" + std::to_string(r.frame_count) + ")";
                draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 16}, kMonoFont, 11.5, prov, pal.accent});
                py += 18.0;
                const std::string cpu = "CPU Total P50=" + std::to_string(static_cast<int>(r.cpu_total_us.p50_us)) +
                                        "us  P95=" + std::to_string(static_cast<int>(r.cpu_total_us.p95_us)) +
                                        "us  GPU Pass=" + (r.gpu_pass_us ? (std::to_string(static_cast<int>(r.gpu_pass_us->p50_us)) + "us") : "null (unsupported)");
                draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 16}, kMonoFont, 11.5, cpu, pal.text_primary});
                py += 18.0;
                const double ws_mib = r.peak_process_working_set_bytes
                                          ? (static_cast<double>(*r.peak_process_working_set_bytes) / (1024.0 * 1024.0))
                                          : 0.0;
                const std::string mem = "Peak Process WorkingSet=" + std::to_string(static_cast<int>(ws_mib)) +
                                        " MiB  |  Core PMR=" + std::to_string(r.peak_core_pmr_bytes) + " B";
                draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 16}, kMonoFont, 11.5, mem, pal.text_ok});
            } else {
                draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 16}, kMonoFont, 11.5, "Click Start Capture to sample real CPU & WorkingSet metrics.", pal.text_muted});
            }
        } else if (bottom_tab_ == BottomPanelTab::debugger) {
            // Debugger / DAP 패널
            const core::LayoutRect b1{editor_x + 10, py, 108, 22};
            const core::LayoutRect b2{editor_x + 124, py, 108, 22};
            const core::LayoutRect b3{editor_x + 238, py, 100, 22};
            const core::LayoutRect b4{editor_x + 344, py, 128, 22};
            draws.push_back(core::FillRect{b1, pal.button_bg});
            draws.push_back(core::DrawText{{b1.x + 8, py + 3, 94, 16}, kUiFont, 11.5, "Launch DAP", pal.text_primary});
            hit_regions_.push_back(HitRegion{b1, "button", "dbg_launch", 0});
            draws.push_back(core::FillRect{b2, pal.button_bg});
            draws.push_back(core::DrawText{{b2.x + 8, py + 3, 94, 16}, kUiFont, 11.5, "Step (F10)", pal.text_primary});
            hit_regions_.push_back(HitRegion{b2, "button", "dbg_step", 0});
            draws.push_back(core::FillRect{b3, pal.button_bg});
            draws.push_back(core::DrawText{{b3.x + 8, py + 3, 84, 16}, kUiFont, 11.5, "Terminate", pal.text_primary});
            hit_regions_.push_back(HitRegion{b3, "button", "dbg_term", 0});
            draws.push_back(core::FillRect{b4, pal.button_bg});
            draws.push_back(core::DrawText{{b4.x + 8, py + 3, 112, 16}, kUiFont, 11.5, "Toggle BP (F9)", pal.text_primary});
            hit_regions_.push_back(HitRegion{b4, "button", "dbg_bp", 0});
            py += 28.0;
            const std::string dbg_info =
                "DAP Outbound Frames: " + std::to_string(dap_outbound_count_) +
                "  |  Breakpoints: " + std::to_string(debugger_->breakpoints().size()) +
                "  |  CallStack: " + std::to_string(debugger_->callStack().size());
            draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 16}, kMonoFont, 11.5, dbg_info, pal.accent});
            py += 18.0;
            for (const auto& f : debugger_->callStack()) {
                const std::string fl = "Frame #" + std::to_string(f.id) + "  " + f.name + "  (" + f.file + ":" + std::to_string(f.line) + ")";
                draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 16}, kMonoFont, 11.5, fl, pal.text_primary});
                py += 18.0;
            }
            for (const auto& w : debugger_->watches()) {
                const std::string wl = "Watch: " + w.expression + " = " + w.value.value_or("<pending>") +
                                       (w.type_name ? (" (" + *w.type_name + ")") : "");
                draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 16}, kMonoFont, 11.5, wl, pal.text_ok});
                py += 18.0;
            }
        } else {
            // LSP (GXML LSP + clangd) 패널
            const std::string hdr =
                "LSP Servers: " + (lsp_server_summary_.empty() ? "Not queried" : lsp_server_summary_) +
                "  |  Completions: " + std::to_string(lsp_completions_.size()) +
                "  |  Defs: " + std::to_string(lsp_definitions_.size()) +
                "  |  Diags: " + std::to_string(lsp_diagnostics_.size());
            draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 16}, kMonoFont, 11.5, hdr, pal.accent});
            py += 18.0;
            if (!lsp_hover_text_.empty()) {
                draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 16}, kMonoFont, 11.5, "Hover: " + lsp_hover_text_, pal.text_ok});
                py += 18.0;
            }
            for (std::size_t i = 0; i < lsp_definitions_.size() && i < 2; ++i) {
                const auto& loc = lsp_definitions_[i];
                const std::string line = "Def -> " + loc.uri + ":" + std::to_string(loc.range.start.line + 1) +
                                         ":" + std::to_string(loc.range.start.character + 1);
                draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 16}, kMonoFont, 11.5, line, pal.text_primary});
                py += 18.0;
            }
            for (std::size_t i = 0; i < lsp_diagnostics_.size() && i < 2; ++i) {
                const auto& d = lsp_diagnostics_[i];
                const std::string line = "Diag [" + std::to_string(d.range.start.line + 1) + ":" +
                                         std::to_string(d.range.start.character + 1) + "] " + d.message;
                draws.push_back(core::DrawText{{editor_x + 10, py, editor_w - 20, 16}, kMonoFont, 11.5, line, pal.text_warn});
                py += 18.0;
            }
        }

        // 5. 최하단 Status Bar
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
                search_input_active_ = false;
                if (h.kind == "file") {
                    (void)openFileTab(h.target);
                } else if (h.kind == "tab") {
                    (void)shell_->activateDocument(static_cast<core::TabId>(std::stoull(h.target)));
                } else if (h.kind == "editor_line") {
                    moveCursorToLine(static_cast<core::TabId>(std::stoull(h.target)), h.line_hint);
                } else if (h.kind == "bottom_tab") {
                    if (h.target == "output") bottom_tab_ = BottomPanelTab::output;
                    else if (h.target == "search") { bottom_tab_ = BottomPanelTab::search; search_input_active_ = true; }
                    else if (h.target == "git") { bottom_tab_ = BottomPanelTab::git; refreshGitStatus(); }
                    else if (h.target == "profiler") bottom_tab_ = BottomPanelTab::profiler;
                    else if (h.target == "debugger") bottom_tab_ = BottomPanelTab::debugger;
                    else if (h.target == "lsp") bottom_tab_ = BottomPanelTab::lsp;
                } else if (h.kind == "search_hit") {
                    (void)openFileTab(h.target, h.line_hint);
                } else if (h.kind == "git_stage") {
                    (void)stagePathExplicit(h.target);
                } else if (h.kind == "git_unstage") {
                    (void)unstagePathExplicit(h.target);
                } else if (h.kind == "dsg_node") {
                    (void)designer_->selectNodes({h.target});
                    status_note_ = "Designer selected #" + h.target;
                } else if (h.kind == "button") {
                    if (h.target == "save") (void)saveActiveTabToDisk();
                    else if (h.target == "build") (void)runBuildCommand();
                    else if (h.target == "git") { bottom_tab_ = BottomPanelTab::git; refreshGitStatus(); }
                    else if (h.target == "search_mode") { bottom_tab_ = BottomPanelTab::search; search_input_active_ = true; }
                    else if (h.target == "git_commit") (void)commitStagedExplicit("ide: commit staged changes");
                    else if (h.target == "prof_start") (void)startProfilerCapture();
                    else if (h.target == "prof_stop") (void)stopProfilerCapture();
                    else if (h.target == "dbg_launch") (void)launchDebugSession();
                    else if (h.target == "dbg_step") (void)stepOverDebug();
                    else if (h.target == "dbg_term") (void)terminateDebugSession();
                    else if (h.target == "dbg_bp") (void)toggleBreakpointAtCursor();
                    else if (h.target == "toggle_designer") setDesignerSplit(!designer_split_);
                    else if (h.target == "dsg_add_btn") (void)insertDesignerButtonInIde("IDE Split Btn");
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
    core::ProfilerSessionModel& profiler() noexcept { return *profiler_; }
    core::DebugSessionModel& debugger() noexcept { return *debugger_; }
    core::DesignerEngine& designer() noexcept { return *designer_; }
    // CMakePresets.json에서 프리셋 로드 (자동 실행 금지: idle 유지)
    bool loadCMakePresetsFromDisk() {
        const auto text = readTextFile(project_root_ / "CMakePresets.json");
        if (!text) return false;
        std::vector<core::BuildPreset> parsed;
        std::size_t pos = text->find("\"configurePresets\"");
        if (pos == std::string::npos) return false;
        while (true) {
            const std::size_t name_k = text->find("\"name\"", pos);
            if (name_k == std::string::npos) break;
            const std::size_t q1 = text->find('"', name_k + 6);
            if (q1 == std::string::npos) break;
            const std::size_t q2 = text->find('"', q1 + 1);
            if (q2 == std::string::npos) break;
            core::BuildPreset p{};
            p.name = text->substr(q1 + 1, q2 - q1 - 1);
            p.display_name = p.name;
            p.generator = "Visual Studio 17 2022";
            p.binary_dir = "build/" + p.name;
            p.build_type = (p.name.find("debug") != std::string::npos) ? "Debug" : "Release";
            p.enable_aot = true;
            parsed.push_back(std::move(p));
            pos = q2 + 1;
        }
        if (parsed.empty()) return false;
        return build_->loadPresets(std::move(parsed)).has_value();
    }

    // 실제 AOT 컴파일(tools/gxmlc.py --compile-ir --markup ... --style ... --output ... --source-map ...) 실행
    bool runAotCompile(std::string_view preset_name, std::string_view rel_gxml, std::string_view rel_gcss,
                       const fs::path& out_ir, const fs::path& out_sourcemap) {
        const auto gxmlc = findGxmlcScript();
        if (!gxmlc) return false;
        const auto run_id = build_->startRun(core::BuildStage::aot_compile, preset_name, rel_gxml);
        if (!run_id) return false;
        const fs::path in_gxml = project_root_ / fs::path(rel_gxml);
        const fs::path in_gcss = project_root_ / fs::path(rel_gcss);
        const std::string cmd = "py \"" + gxmlc->string() + "\" --compile-ir --markup \"" + in_gxml.string() +
                                "\" --style \"" + in_gcss.string() +
                                "\" --output \"" + out_ir.string() + "\" --source-map \"" + out_sourcemap.string() + "\"";
        const ProcessResult proc = runWindowsCommand(cmd, project_root_);
        (void)build_->appendOutput(*run_id, proc.output);
        const auto summary = build_->finishRun(*run_id, proc.exit_code);
        return summary && summary->state == core::BuildRunState::succeeded;
    }

    // 실제 CMake Configure / Build / Run 명령 실행 및 구조화 진단 수집
    std::optional<core::BuildRunSummary> runPipelineCommand(core::BuildStage stage, std::string_view preset_name,
                                                            std::string_view target_name, const std::string& cmd,
                                                            std::string* captured_output = nullptr) {
        bottom_tab_ = BottomPanelTab::output;
        const auto run_id = build_->startRun(stage, preset_name, target_name);
        if (!run_id) return std::nullopt;
        const ProcessResult proc = runWindowsCommand(cmd, project_root_);
        if (captured_output) *captured_output = proc.output;
        (void)build_->appendOutput(*run_id, proc.output);
        const auto summary = build_->finishRun(*run_id, proc.exit_code);
        if (!summary) return std::nullopt;
        return *summary;
    }

    // 실제 실행 중인 Win32 프로세스 취소 검증 (running -> requestCancel -> TerminateProcess -> cancelled)
    std::optional<core::BuildRunSummary> runCancellableCommand(core::BuildStage stage, std::string_view preset_name,
                                                               const std::string& cmd, std::uint32_t cancel_after_ms) {
        bottom_tab_ = BottomPanelTab::output;
        const auto run_id = build_->startRun(stage, preset_name, "CancelTest");
        if (!run_id) return std::nullopt;

        STARTUPINFOA si{};
        si.cb = sizeof(STARTUPINFOA);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        std::string full_cmd = "cmd.exe /c " + cmd;
        const std::string cwd = project_root_.string();
        if (!CreateProcessA(nullptr, full_cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                            nullptr, cwd.c_str(), &si, &pi)) {
            (void)build_->finishRun(*run_id, -1);
            return std::nullopt;
        }
        CloseHandle(pi.hThread);
        Sleep(cancel_after_ms);
        (void)build_->requestCancel(*run_id);
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 2000);
        CloseHandle(pi.hProcess);
        const auto summary = build_->finishRun(*run_id, -1);
        if (!summary) return std::nullopt;
        return *summary;
    }

    const std::optional<core::ProfilerAggregateReport>& lastProfileReport() const noexcept { return last_profile_report_; }
    std::size_t dapOutboundCount() const noexcept { return dap_outbound_count_; }
    const std::vector<core::WorkspaceSearchHit>& searchHits() const noexcept { return search_hits_; }
    const std::vector<core::CompletionItem>& lspCompletions() const noexcept { return lsp_completions_; }
    const std::vector<core::LanguageLocation>& lspDefinitions() const noexcept { return lsp_definitions_; }
    const std::vector<core::LanguageDiagnostic>& lspDiagnostics() const noexcept { return lsp_diagnostics_; }
    const std::string& lspHoverText() const noexcept { return lsp_hover_text_; }

    // 실제 tools/gxml_lsp.py 프로세스 연동: 자동완성 + 호버 + 오류 진단 + 정상 복구
    bool runRealGxmlLspCheck(std::string_view rel_path) {
        const auto script = findGxmlLspScript();
        if (!script) return false;
        const fs::path full_path = project_root_ / fs::path(rel_path);
        const auto content = readTextFile(full_path);
        if (!content) return false;

        auto doc = core::TextDocument::create(*content);
        if (!doc) return false;

        LspProcessBridge bridge;
        const std::string cmd = "py \"" + script->string() + "\"";
        const std::string root_uri = pathToFileUri(project_root_);
        const std::string doc_uri = pathToFileUri(full_path);
        if (!bridge.start(cmd, project_root_, root_uri)) return false;

        if (!bridge.session()->openDocument(doc_uri, "gxml", **doc) || !bridge.flushOutgoing()) return false;

        // 1) 자동완성 요청 (Button 태그 위치)
        const std::size_t btn_pos = content->find("Button");
        const core::LspPosition pos = (btn_pos != std::string::npos)
            ? core::utf8ByteToLspPosition(**doc, btn_pos).value_or(core::LspPosition{0, 1})
            : core::LspPosition{0, 1};
        const auto comp_req = bridge.session()->requestCompletion(doc_uri, (*doc)->revision(), pos);
        if (!comp_req || !bridge.flushOutgoing()) return false;
        bool got_comp = bridge.waitForEvent([&](const core::LspEvent& ev) {
            if (const auto* cl = std::get_if<core::VersionedCompletionList>(&ev)) {
                if (cl->request_id == *comp_req) {
                    lsp_completions_ = cl->items;
                    return true;
                }
            }
            return false;
        }, 4000);
        if (!got_comp || lsp_completions_.empty()) return false;

        // 2) 호버 요청
        const auto hover_req = bridge.session()->requestHover(doc_uri, (*doc)->revision(), pos);
        if (!hover_req || !bridge.flushOutgoing()) return false;
        (void)bridge.waitForEvent([&](const core::LspEvent& ev) {
            if (const auto* hv = std::get_if<core::VersionedHoverResult>(&ev)) {
                if (hv->request_id == *hover_req) {
                    lsp_hover_text_ = hv->contents;
                    return true;
                }
            }
            return false;
        }, 3000);

        // 3) 의도적 오류 문서 변경 -> 진단 수신 확인
        const std::string broken_gxml = "<Column id=\"root\"><UnknownWidget foo=\"1\"/></Column>\n";
        const std::array<core::TextDocumentEdit, 1> edits{{{0, (*doc)->byteLength(), broken_gxml}}};
        (void)(*doc)->applyEdits((*doc)->revision(), edits);
        if (!bridge.session()->changeDocument(doc_uri, **doc) || !bridge.flushOutgoing()) return false;
        bool got_diag = bridge.waitForEvent([&](const core::LspEvent& ev) {
            if (const auto* dg = std::get_if<core::VersionedDiagnostics>(&ev)) {
                if (!dg->items.empty()) {
                    lsp_diagnostics_ = dg->items;
                    return true;
                }
            }
            return false;
        }, 4000);
        if (!got_diag || lsp_diagnostics_.empty()) return false;

        if (!lsp_server_summary_.empty()) lsp_server_summary_ += " + ";
        lsp_server_summary_ += bridge.serverName().empty() ? "gxml-lsp" : bridge.serverName();
        bridge.close();
        return true;
    }

    // 실제 clangd 프로세스 연동: C++ 크로스 파일 정의 이동 + 호버 (설치 시 필수 검증)
    bool runRealCppClangdCheck(std::string_view rel_cpp, std::string_view symbol_to_jump, std::string_view expected_target_rel) {
        const auto clangd = findClangdExecutable();
        if (!clangd) return false;
        const fs::path full_cpp = project_root_ / fs::path(rel_cpp);
        const auto content = readTextFile(full_cpp);
        if (!content) return false;
        const std::size_t sym_offset = content->find(symbol_to_jump);
        if (sym_offset == std::string::npos) return false;

        auto doc = core::TextDocument::create(*content);
        if (!doc) return false;
        const auto lsp_pos = core::utf8ByteToLspPosition(**doc, sym_offset);
        if (!lsp_pos) return false;

        LspProcessBridge bridge;
        const std::string cmd = "\"" + clangd->string() + "\" --log=error --background-index=false";
        const std::string root_uri = pathToFileUri(project_root_);
        const std::string doc_uri = pathToFileUri(full_cpp);
        if (!bridge.start(cmd, project_root_, root_uri)) return false;

        if (!bridge.session()->openDocument(doc_uri, "cpp", **doc) || !bridge.flushOutgoing()) return false;

        // 크로스 파일 정의 이동 요청
        const auto def_req = bridge.session()->requestDefinition(doc_uri, (*doc)->revision(), *lsp_pos);
        if (!def_req || !bridge.flushOutgoing()) return false;
        bool got_def = bridge.waitForEvent([&](const core::LspEvent& ev) {
            if (const auto* nav = std::get_if<core::VersionedNavigationResult>(&ev)) {
                if (nav->request_id == *def_req) {
                    lsp_definitions_ = nav->locations;
                    return true;
                }
            }
            return false;
        }, 6000);
        if (!got_def || lsp_definitions_.empty()) return false;

        // 정의 위치가 기대 대상 파일(helper.hpp)을 가리키는지 확인 후 IDE 탭으로 실제 이동
        const std::string target_name = fs::path(expected_target_rel).filename().string();
        bool matched = false;
        for (const auto& loc : lsp_definitions_) {
            if (loc.uri.find(target_name) != std::string::npos) {
                matched = true;
                if (openFileTab(std::string(expected_target_rel))) {
                    if (auto active = shell_->activeDocument(); active && *active) {
                        view_states_[**active].scroll_line = loc.range.start.line;
                        if (auto target_text = readTextFile(project_root_ / fs::path(expected_target_rel))) {
                            if (auto target_doc = core::TextDocument::create(*target_text)) {
                                if (auto byte_off = core::lspPositionToUtf8Byte(**target_doc, loc.range.start)) {
                                    view_states_[**active].cursor_byte = *byte_off;
                                }
                            }
                        }
                    }
                }
                break;
            }
        }
        if (!matched) return false;

        if (!lsp_server_summary_.empty()) lsp_server_summary_ += " + ";
        lsp_server_summary_ += bridge.serverName().empty() ? "clangd" : bridge.serverName();
        bridge.close();
        return true;
    }

private:
    fs::path project_root_;
    std::string build_command_;
    std::string status_note_{"Ready"};
    BottomPanelTab bottom_tab_{BottomPanelTab::output};
    bool search_input_active_{false};
    bool designer_split_{false};
    std::uint64_t designer_widget_seq_{0};
    std::string search_query_;
    std::vector<core::WorkspaceSearchHit> search_hits_;
    std::string lsp_server_summary_;
    std::string lsp_hover_text_;
    std::vector<core::CompletionItem> lsp_completions_;
    std::vector<core::LanguageLocation> lsp_definitions_;
    std::vector<core::LanguageDiagnostic> lsp_diagnostics_;
    std::unordered_map<core::TabId, EditorViewState> view_states_;
    std::optional<std::uint64_t> active_capture_id_;
    std::uint64_t profiler_frame_seq_{0};
    std::optional<core::ProfilerAggregateReport> last_profile_report_;
    std::optional<std::uint64_t> active_debug_sid_;
    std::size_t dap_outbound_count_{0};
    std::unique_ptr<core::IdeWorkspaceShell> shell_;
    std::unique_ptr<core::WorkspaceIndex> index_;
    std::unique_ptr<core::BuildPipelineModel> build_;
    std::unique_ptr<core::GitWorkspaceModel> git_;
    std::unique_ptr<core::ProfilerSessionModel> profiler_;
    std::unique_ptr<core::DebugSessionModel> debugger_;
    std::unique_ptr<core::DesignerEngine> designer_;
    std::unique_ptr<sdk::Renderer> renderer_;
    std::vector<HitRegion> hit_regions_;
};

int runOffscreenVerification(bool use_warp) {
    const fs::path temp_proj = fs::temp_directory_path() / "graphicsui_ide_mvp_verify";
    std::error_code ec;
    fs::remove_all(temp_proj, ec);
    fs::create_directories(temp_proj / "src", ec);
    fs::create_directories(temp_proj / "ui", ec);
    if (!writeTextFile(temp_proj / "CMakeLists.txt", "cmake_minimum_required(VERSION 3.25)\nproject(IdeVerify)\n") ||
        !writeTextFile(temp_proj / "src" / "helper.hpp", "#pragma once\ninline int helperValue() { return 42; }\n") ||
        !writeTextFile(temp_proj / "src" / "main.cpp", "#include \"helper.hpp\"\nint targetSymbol() {\n    return helperValue();\n}\n") ||
        !writeTextFile(temp_proj / "ui" / "view.gxml", "<Column id=\"root\"><Button id=\"ok\" text=\"OK\"/></Column>\n")) {
        std::cerr << "Failed to create temporary verification project\n";
        return 1;
    }

    // 격리된 임시 로컬 Git 저장소 초기화 (실제 git CLI 연동 검증)
    const ProcessResult gi = runWindowsCommand(
        "git init && git config user.email verify@local && git config user.name Verify && git add . && git commit -m \"init\"",
        temp_proj);
    const bool has_git = gi.launched && gi.exit_code == 0;

    NativeIdeApp app;
    if (!app.init(use_warp, false, temp_proj, "echo src/main.cpp(3,5): warning C4101: unused && echo BuildDone")) {
        std::cerr << "NativeIdeApp::init failed\n";
        return 1;
    }

    if (app.build().runCount() != 0 || app.git().mutationCount() != 0 || app.index().fileCount() < 3) {
        std::cerr << "Initial project/build/git invariants failed\n";
        return 1;
    }

    // 1. Profiler 실제 캡처 시작 + D3D12 오프스크린 렌더링 (초기 프레임)
    if (!app.startProfilerCapture()) return 1;
    const auto t0 = std::chrono::steady_clock::now();
    const auto list1 = app.buildFrame(1280.0, 720.0);
    const auto t1 = std::chrono::steady_clock::now();
    if (!list1) return 1;
    const auto out1 = app.renderer().render(
        *list1, sdk::OffscreenTarget{1280, 720, sdk::Format::rgba8_unorm, {24, 26, 31, 255}});
    const auto t2 = std::chrono::steady_clock::now();
    if (!out1 || !std::holds_alternative<sdk::OffscreenImage>(*out1)) return 1;
    app.recordProfilerFrame(
        std::chrono::duration<double, std::micro>(t1 - t0).count(),
        std::chrono::duration<double, std::micro>(t2 - t1).count());
    const auto& img1 = std::get<sdk::OffscreenImage>(*out1);
    if (img1.validation_errors && *img1.validation_errors != 0) return 1;

    // 2. 전체 프로젝트 검색 -> 검색 결과 위치로 파일 열기 & 커서 줄 중간 삽입 -> 실제 디스크 저장
    if (!app.runWorkspaceSearch("targetSymbol") || app.searchHits().empty()) {
        std::cerr << "WorkspaceIndex search failed\n";
        return 1;
    }
    const auto hit = app.searchHits().front();
    if (!app.openFileTab(hit.path, hit.line)) return 1;
    if (!app.insertTextAtCursor("/* mid-line edit */ ")) return 1;
    if (!app.saveActiveTabToDisk()) return 1;
    const auto saved = readTextFile(temp_proj / "src" / "main.cpp");
    if (!saved || saved->find("/* mid-line edit */ int targetSymbol()") == std::string::npos) {
        std::cerr << "Mid-line cursor edit + disk save verification failed\n";
        return 1;
    }

    // 3. 실제 로컬 Git 저장소 대상 명시적 Stage -> Commit 검증
    if (has_git) {
        app.setBottomTab(BottomPanelTab::git);
        app.refreshGitStatus();
        if (app.git().unstagedEntries().empty()) {
            std::cerr << "Expected unstaged change after disk save\n";
            return 1;
        }
        if (!app.stagePathExplicit("src/main.cpp") || app.git().stagedEntries().size() != 1 ||
            app.git().mutationCount() != 1) {
            std::cerr << "Explicit Git stage failed\n";
            return 1;
        }
        if (!app.commitStagedExplicit("test: explicit ide commit") || !app.git().entries().empty() ||
            app.git().mutationCount() != 2) {
            std::cerr << "Explicit Git commit failed\n";
            return 1;
        }
    }

    // 4. 실제 빌드 프로세스 실행 + Debugger(BP/Launch/Step/Terminate) + Profiler 보고서 검증
    if (!app.runBuildCommand()) return 1;
    if (app.build().runCount() != 1 || app.build().summary().state != core::BuildRunState::succeeded ||
        app.build().summary().warning_count != 1) {
        std::cerr << "Real process build & diagnostic parsing failed\n";
        return 1;
    }

    if (!app.toggleBreakpointAtCursor() || app.debugger().breakpoints().size() != 1) {
        std::cerr << "Breakpoint toggle failed\n";
        return 1;
    }
    if (!app.launchDebugSession() || !app.stepOverDebug() || !app.terminateDebugSession() ||
        app.dapOutboundCount() < 5) {
        std::cerr << "DebugSessionModel DAP lifecycle failed\n";
        return 1;
    }

    // 5. IDE 내부 .gxml 탭 열기 -> Embedded Designer Split -> 위젯 삽입 -> IDE 문서 동기화 & 디스크 저장 검증
    if (!app.openFileTab("ui/view.gxml")) return 1;
    app.setDesignerSplit(true);
    if (!app.insertDesignerButtonInIde("IDE Split Btn") || !app.saveActiveTabToDisk()) {
        std::cerr << "Embedded Designer split edit & disk save failed\n";
        return 1;
    }
    const auto saved_gxml = readTextFile(temp_proj / "ui" / "view.gxml");
    if (!saved_gxml || saved_gxml->find("IDE Split Btn") == std::string::npos ||
        app.designer().nodes().size() < 3) {
        std::cerr << "Embedded Designer GXML sync verification failed\n";
        return 1;
    }

    // 6. 실제 GXML LSP (tools/gxml_lsp.py) + 실제 clangd C++ LSP E2E 검증 (P15-21)
    if (!app.runRealGxmlLspCheck("ui/view.gxml")) {
        std::cerr << "Real GXML LSP (tools/gxml_lsp.py) verification failed\n";
        return 1;
    }
    const bool has_clangd = findClangdExecutable().has_value();
    if (has_clangd) {
        if (!app.runRealCppClangdCheck("src/main.cpp", "helperValue", "src/helper.hpp")) {
            std::cerr << "Real clangd C++ cross-file definition verification failed\n";
            return 1;
        }
    }

    app.setBottomTab(BottomPanelTab::lsp);
    const auto t3 = std::chrono::steady_clock::now();
    const auto list2 = app.buildFrame(1280.0, 720.0);
    const auto t4 = std::chrono::steady_clock::now();
    if (!list2) return 1;
    const auto out2 = app.renderer().render(
        *list2, sdk::OffscreenTarget{1280, 720, sdk::Format::rgba8_unorm, {24, 26, 31, 255}});
    const auto t5 = std::chrono::steady_clock::now();
    if (!out2 || !std::holds_alternative<sdk::OffscreenImage>(*out2)) return 1;
    app.recordProfilerFrame(
        std::chrono::duration<double, std::micro>(t4 - t3).count(),
        std::chrono::duration<double, std::micro>(t5 - t4).count());
    if (!app.stopProfilerCapture() || !app.lastProfileReport() ||
        app.lastProfileReport()->frame_count != 2 ||
        app.lastProfileReport()->gpu_pass_us.has_value() ||
        !app.lastProfileReport()->peak_process_working_set_bytes.has_value() ||
        *app.lastProfileReport()->peak_process_working_set_bytes == 0) {
        std::cerr << "ProfilerSessionModel real CPU/WorkingSet report verification failed\n";
        return 1;
    }

    const auto& img2 = std::get<sdk::OffscreenImage>(*out2);
    if (img2.validation_errors && *img2.validation_errors != 0) return 1;

    std::size_t changed_pixels = 0;
    for (std::size_t i = 0; i < img1.pixels.size() && i < img2.pixels.size(); ++i) {
        if (img1.pixels[i] != img2.pixels[i]) ++changed_pixels;
    }
    if (changed_pixels < 500) {
        std::cerr << "Expected visible D3D12 pixel changes, got " << changed_pixels << "\n";
        return 1;
    }

    fs::remove_all(temp_proj, ec);
    std::cout << "sdk_ide_mvp_warp PASS (changed_pixels=" << changed_pixels
              << ", search_hits=" << app.searchHits().size()
              << ", git_mutations=" << app.git().mutationCount()
              << ", diagnostics=" << app.build().diagnostics().size()
              << ", dap_frames=" << app.dapOutboundCount()
              << ", prof_frames=" << app.lastProfileReport()->frame_count
              << ", lsp_completions=" << app.lspCompletions().size()
              << ", lsp_defs=" << app.lspDefinitions().size()
              << ", lsp_diags=" << app.lspDiagnostics().size() << ")\n";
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
        case WM_MOUSEWHEEL:
            if (st && st->app) {
                const int delta = GET_WHEEL_DELTA_WPARAM(wp);
                st->app->scrollActiveEditor(delta > 0 ? -3 : 3);
                st->dirty = true;
            }
            return 0;
        case WM_KEYDOWN:
            if (st && st->app) {
                const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                if (ctrl && wp == 'S') {
                    (void)st->app->saveActiveTabToDisk();
                    st->dirty = true;
                } else if (ctrl && wp == 'F') {
                    st->app->setBottomTab(BottomPanelTab::search);
                    st->app->setSearchInputActive(true);
                    st->dirty = true;
                } else if (wp == VK_ESCAPE) {
                    st->app->setSearchInputActive(false);
                    st->dirty = true;
                } else if (wp == VK_F7) {
                    (void)st->app->runBuildCommand();
                    st->dirty = true;
                } else if (wp == VK_F5) {
                    st->app->refreshGitStatus();
                    st->dirty = true;
                } else if (wp == VK_F9) {
                    (void)st->app->toggleBreakpointAtCursor();
                    st->dirty = true;
                } else if (wp == VK_F10) {
                    (void)st->app->stepOverDebug();
                    st->dirty = true;
                } else if (wp == VK_LEFT) {
                    st->app->moveCursorLeft();
                    st->dirty = true;
                } else if (wp == VK_RIGHT) {
                    st->app->moveCursorRight();
                    st->dirty = true;
                } else if (wp == VK_UP) {
                    st->app->moveCursorVertical(-1);
                    st->dirty = true;
                } else if (wp == VK_DOWN) {
                    st->app->moveCursorVertical(1);
                    st->dirty = true;
                } else if (wp == VK_BACK) {
                    if (st->app->searchInputActive()) {
                        std::string q = st->app->searchQuery();
                        if (!q.empty()) q.pop_back();
                        (void)st->app->runWorkspaceSearch(q);
                    } else {
                        (void)st->app->backspaceAtCursor();
                    }
                    st->dirty = true;
                } else if (wp == VK_RETURN) {
                    if (!st->app->searchInputActive()) {
                        (void)st->app->insertTextAtCursor("\n");
                        st->dirty = true;
                    }
                }
            }
            return 0;
        case WM_CHAR:
            if (st && st->app && wp >= 0x20 && wp != 0x7F) {
                const wchar_t wc = static_cast<wchar_t>(wp);
                char utf8[8]{};
                const int len = WideCharToMultiByte(CP_UTF8, 0, &wc, 1, utf8, sizeof(utf8), nullptr, nullptr);
                if (len > 0) {
                    const std::string_view sv(utf8, static_cast<std::size_t>(len));
                    if (st->app->searchInputActive()) {
                        (void)st->app->runWorkspaceSearch(st->app->searchQuery() + std::string(sv));
                    } else {
                        (void)st->app->insertTextAtCursor(sv);
                    }
                    st->dirty = true;
                }
            }
            return 0;
        case WM_PAINT:
            ValidateRect(hwnd, nullptr);
            if (st) st->dirty = true;
            return 0;
        case WM_TIMER:
            if (wp == 1) {
                KillTimer(hwnd, 1);
                PostQuitMessage(0);
                return 0;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

double queryProcessCpuMs() {
    FILETIME create_ft{}, exit_ft{}, kernel_ft{}, user_ft{};
    if (!GetProcessTimes(GetCurrentProcess(), &create_ft, &exit_ft, &kernel_ft, &user_ft)) {
        return 0.0;
    }
    ULARGE_INTEGER k{}, u{};
    k.LowPart = kernel_ft.dwLowDateTime;
    k.HighPart = kernel_ft.dwHighDateTime;
    u.LowPart = user_ft.dwLowDateTime;
    u.HighPart = user_ft.dwHighDateTime;
    return static_cast<double>(k.QuadPart + u.QuadPart) / 10000.0;
}

std::uint64_t queryWorkingSetBytes() {
    PROCESS_MEMORY_COUNTERS pmc{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return 0;
    }
    return static_cast<std::uint64_t>(pmc.WorkingSetSize);
}

int runLongRunSoak(bool use_warp, const fs::path& project_root, const std::string& build_cmd, std::uint32_t soak_sec) {
    using Clock = std::chrono::steady_clock;
    NativeIdeApp app;
    if (!app.init(use_warp, true, project_root, build_cmd)) return 1;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ideWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"GraphicsUINativeIdeSoakWindow";
    RegisterClassExW(&wc);

    InteractiveWindowState state{&app, 1280, 720, true};
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"GraphicsUI Native IDE Soak (Hidden)",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1280, 720,
        nullptr, nullptr, wc.hInstance, &state);
    if (!hwnd) return 1;

    RECT rc{};
    GetClientRect(hwnd, &rc);
    state.width = static_cast<std::uint32_t>(std::max<LONG>(1, rc.right - rc.left));
    state.height = static_cast<std::uint32_t>(std::max<LONG>(1, rc.bottom - rc.top));
    if (!app.renderer().attachSurface(sdk::Win32Surface{hwnd, state.width, state.height})) {
        DestroyWindow(hwnd);
        return 1;
    }

    auto presentOnce = [&]() -> bool {
        if (const auto dl = app.buildFrame(static_cast<double>(state.width), static_cast<double>(state.height)); dl) {
            return static_cast<bool>(app.renderer().presentSurface(*dl, {24, 26, 31, 255}, {1.0}, false));
        }
        return false;
    };

    // 워밍업 3프레임 후 기준선(Working Set / GDI / USER 핸들) 채집
    for (int w = 0; w < 3; ++w) {
        if (!presentOnce()) return 1;
    }
    const double ws_start_mib = static_cast<double>(queryWorkingSetBytes()) / (1024.0 * 1024.0);
    const DWORD gdi_start = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    const DWORD user_start = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);

    const auto t_start = Clock::now();
    const auto soak_dur = std::chrono::seconds(soak_sec);
    const auto half_dur = std::chrono::milliseconds(static_cast<long long>(soak_sec) * 500LL);
    double ws_mid_mib = ws_start_mib;
    bool mid_recorded = false;
    std::vector<double> frame_ms;
    frame_ms.reserve(static_cast<std::size_t>(soak_sec) * 25ULL);
    std::uint64_t frames = 0;
    MSG msg{};

    while (Clock::now() - t_start < soak_dur) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        const auto f0 = Clock::now();
        // 실제 IDE 편집(삽입/백스페이스 교대) + 프레임 빌드 + D3D12 SwapChain Present
        if ((frames % 2) == 0) {
            (void)app.insertTextAtCursor("x");
        } else {
            (void)app.backspaceAtCursor();
        }
        if ((frames % 20) == 0) {
            (void)app.runWorkspaceSearch("start");
        }
        if (!presentOnce()) {
            (void)app.renderer().detachSurface();
            DestroyWindow(hwnd);
            return 1;
        }
        const auto f1 = Clock::now();
        frame_ms.push_back(std::chrono::duration<double, std::milli>(f1 - f0).count());
        ++frames;
        if (!mid_recorded && (Clock::now() - t_start >= half_dur)) {
            ws_mid_mib = static_cast<double>(queryWorkingSetBytes()) / (1024.0 * 1024.0);
            mid_recorded = true;
        }
        Sleep(30);
    }

    const double ws_end_mib = static_cast<double>(queryWorkingSetBytes()) / (1024.0 * 1024.0);
    // 10초 유휴 정리 구간 (GetMessageW 커널 대기)
    SetTimer(hwnd, 1, 10000, nullptr);
    std::uint64_t idle_wakeups = 0;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        ++idle_wakeups;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    const double ws_after_idle_mib = static_cast<double>(queryWorkingSetBytes()) / (1024.0 * 1024.0);
    const DWORD gdi_end = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    const DWORD user_end = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);

    (void)app.renderer().detachSurface();
    DestroyWindow(hwnd);

    std::ranges::sort(frame_ms);
    auto pct = [&](double r) {
        if (frame_ms.empty()) return 0.0;
        const std::size_t idx = std::min(frame_ms.size() - 1, static_cast<std::size_t>(std::ceil(r * frame_ms.size())) - 1);
        return frame_ms[idx];
    };

    std::cout << std::fixed << std::setprecision(3)
              << "SOAK_BENCH PASS app=ide backend=" << (use_warp ? "warp" : "hardware")
              << " soak_sec=" << soak_sec
              << " frames=" << frames
              << " frame_p50_ms=" << pct(0.50)
              << " frame_p95_ms=" << pct(0.95)
              << " frame_p99_ms=" << pct(0.99)
              << " frame_max_ms=" << (frame_ms.empty() ? 0.0 : frame_ms.back())
              << " ws_start_mib=" << ws_start_mib
              << " ws_mid_mib=" << ws_mid_mib
              << " ws_end_mib=" << ws_end_mib
              << " ws_after_idle_mib=" << ws_after_idle_mib
              << " ws_drift_mib=" << (ws_after_idle_mib - ws_start_mib)
              << " gdi_start=" << gdi_start << " gdi_end=" << gdi_end
              << " user_start=" << user_start << " user_end=" << user_end
              << " idle_wakeups=" << idle_wakeups << "\n";
    return 0;
}

int runInteractiveWindow(
    bool use_warp,
    const fs::path& project_root,
    const std::string& build_cmd,
    std::uint32_t bench_idle_ms,
    bool legacy_poll_loop) {
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    NativeIdeApp app;
    if (!app.init(use_warp, true, project_root, build_cmd)) return 1;
    const auto t_init = Clock::now();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ideWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"GraphicsUINativeIdeWindow";
    RegisterClassExW(&wc);

    InteractiveWindowState state{&app, 1280, 720, true};
    // 벤치마크 모드에서는 전경 창을 띄우지 않는 숨김 HWND로 격리 실행한다.
    const DWORD style = (bench_idle_ms > 0) ? WS_OVERLAPPEDWINDOW : (WS_OVERLAPPEDWINDOW | WS_VISIBLE);
    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"GraphicsUI Native IDE (D3D12)",
        style,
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
    const auto t_surface = Clock::now();

    auto presentFrame = [&]() -> bool {
        if (const auto dl = app.buildFrame(static_cast<double>(state.width), static_cast<double>(state.height)); dl) {
            return static_cast<bool>(app.renderer().presentSurface(*dl, {24, 26, 31, 255}, {1.0}, false));
        }
        return false;
    };

    if (!presentFrame()) {
        (void)app.renderer().detachSurface();
        DestroyWindow(hwnd);
        return 1;
    }
    state.dirty = false;
    const auto t_first_present = Clock::now();

    const double idle_cpu_start = queryProcessCpuMs();
    std::uint64_t idle_presents = 0;
    std::uint64_t loop_wakeups = 0;
    if (bench_idle_ms > 0) {
        SetTimer(hwnd, 1, bench_idle_ms, nullptr);
    }

    MSG msg{};
    bool running = true;
    if (legacy_poll_loop) {
        // P18-11 Before 대조군: 기존 PeekMessageW + Sleep(8) 주기적 폴링 루프.
        while (running) {
            ++loop_wakeups;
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
                if (presentFrame()) ++idle_presents;
                state.dirty = false;
            }
            Sleep(8);
        }
    } else {
        // P18-11 After 최적화: GetMessageW 기반 완전 이벤트 구동 루프 (유휴 시 커널 대기, 0 busy-poll).
        while (running) {
            const BOOL gm = GetMessageW(&msg, nullptr, 0, 0);
            if (gm <= 0) break;
            ++loop_wakeups;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);

            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    running = false;
                    break;
                }
                ++loop_wakeups;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (!running) break;

            if (state.dirty) {
                if (presentFrame()) ++idle_presents;
                state.dirty = false;
            }
        }
    }

    const auto t_end = Clock::now();
    const double idle_cpu_ms = std::max(0.0, queryProcessCpuMs() - idle_cpu_start);
    const std::uint64_t working_set_bytes = queryWorkingSetBytes();

    (void)app.renderer().detachSurface();
    DestroyWindow(hwnd);

    if (bench_idle_ms > 0) {
        const auto ms = [](Clock::time_point a, Clock::time_point b) {
            return std::chrono::duration<double, std::milli>(b - a).count();
        };
        std::cout << std::fixed << std::setprecision(3)
                  << "STARTUP_IDLE_BENCH PASS app=ide mode=" << (legacy_poll_loop ? "legacy_poll" : "event_driven")
                  << " backend=" << (use_warp ? "warp" : "hardware")
                  << " app_init_ms=" << ms(t0, t_init)
                  << " window_surface_ms=" << ms(t_init, t_surface)
                  << " first_present_ms=" << ms(t_surface, t_first_present)
                  << " startup_total_ms=" << ms(t0, t_first_present)
                  << " idle_wall_ms=" << ms(t_first_present, t_end)
                  << " idle_cpu_ms=" << idle_cpu_ms
                  << " idle_presents=" << idle_presents
                  << " loop_wakeups=" << loop_wakeups
                  << " working_set_bytes=" << working_set_bytes << "\n";
    }
    return 0;
}

int runBuildAotPipelineVerification(bool use_warp) {
    const fs::path temp_proj = fs::temp_directory_path() / "graphicsui_ide_build_aot_verify";
    std::error_code ec;
    fs::remove_all(temp_proj, ec);
    fs::create_directories(temp_proj / "src", ec);
    fs::create_directories(temp_proj / "ui", ec);
    fs::create_directories(temp_proj / "build", ec);

    const std::string presets_json = R"({
  "version": 3,
  "configurePresets": [
    {
      "name": "win-debug",
      "generator": "Visual Studio 17 2022",
      "architecture": "x64",
      "binaryDir": "${sourceDir}/build/vs"
    },
    {
      "name": "win-release",
      "generator": "Visual Studio 17 2022",
      "architecture": "x64",
      "binaryDir": "${sourceDir}/build/vs"
    }
  ]
})";
    const std::string cmake_lists = R"(cmake_minimum_required(VERSION 3.25)
project(IdeSampleApp LANGUAGES CXX)
add_executable(sample_app src/app.cpp)
)";
    const std::string app_cpp_ok = R"(#include <iostream>
int main() {
    std::cout << "HELLO_IDE_BUILD_RUN_OK\n";
    return 0;
}
)";
    const std::string panel_gxml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<Window xmlns=\"urn:graphics-ui:gxml\" id=\"panel\" width=\"480\">\n"
        "  <Panel id=\"main\">\n"
        "    <Button id=\"run\" text=\"Run\"/>\n"
        "  </Panel>\n"
        "</Window>\n";
    const std::string panel_gcss =
        ":root { background-color: #181C24; color: #E4E8F0; font-id: 1; font-size: 14px; }\n"
        "Panel#main { padding: 12px; gap: 8px; }\n";

    if (!writeTextFile(temp_proj / "CMakePresets.json", presets_json) ||
        !writeTextFile(temp_proj / "CMakeLists.txt", cmake_lists) ||
        !writeTextFile(temp_proj / "src" / "app.cpp", app_cpp_ok) ||
        !writeTextFile(temp_proj / "ui" / "panel.gxml", panel_gxml) ||
        !writeTextFile(temp_proj / "ui" / "panel.gcss", panel_gcss)) {
        std::cerr << "Failed to create clean sample project\n";
        return 1;
    }

    NativeIdeApp app;
    if (!app.init(use_warp, false, temp_proj, "cmake --version")) {
        std::cerr << "NativeIdeApp::init failed\n";
        return 1;
    }
    if (!app.loadCMakePresetsFromDisk() || app.build().presets().size() != 2) {
        std::cerr << "CMakePresets.json load failed\n";
        return 1;
    }
    // 열기 시 자동 실행 금지 검증 (idle 유지, runCount == 0)
    if (app.build().state() != core::BuildRunState::idle || app.build().runCount() != 0) {
        std::cerr << "No-auto-execution-on-open violated\n";
        return 1;
    }

    // 1. 실제 AOT 컴파일 (tools/gxmlc.py --compile-ir --source-map)
    const fs::path out_ir = temp_proj / "build" / "panel.guir";
    const fs::path out_sm = temp_proj / "build" / "panel.sourcemap.json";
    if (!app.runAotCompile("win-release", "ui/panel.gxml", "ui/panel.gcss", out_ir, out_sm) ||
        !fs::is_regular_file(out_ir, ec) || !fs::is_regular_file(out_sm, ec)) {
        std::cerr << "Real AOT compile (gxmlc.py) failed\n";
        return 1;
    }

    // 생성 파일 -> 원본 GXML 소스맵 등록 (컴파일 오류 역매핑 검증용: MSVC 절대 경로 + 상대 경로)
    const std::string abs_app_cpp = (temp_proj / "src" / "app.cpp").generic_string();
    if (!app.build().registerSourceMap({
            {"src/app.cpp", 3, "ui/panel.gxml", 1},
            {abs_app_cpp, 3, "ui/panel.gxml", 1},
        })) {
        std::cerr << "registerSourceMap failed\n";
        return 1;
    }

    // 2. 실제 CMake Configure (--preset win-debug)
    const auto cfg = app.runPipelineCommand(core::BuildStage::configure, "win-debug", "configure",
                                            "cmake --preset win-debug");
    if (!cfg || cfg->state != core::BuildRunState::succeeded) {
        std::cerr << "Real CMake configure failed\n";
        return 1;
    }

    // 3. 실제 Debug 빌드 + 실행
    const auto dbg_build = app.runPipelineCommand(core::BuildStage::build, "win-debug", "sample_app",
                                                  "cmake --build build/vs --config Debug --target sample_app");
    if (!dbg_build || dbg_build->state != core::BuildRunState::succeeded) {
        std::cerr << "Real Debug build failed\n";
        return 1;
    }
    std::string dbg_out;
    const auto dbg_run = app.runPipelineCommand(core::BuildStage::run, "win-debug", "sample_app",
                                                "build\\vs\\Debug\\sample_app.exe", &dbg_out);
    if (!dbg_run || dbg_run->state != core::BuildRunState::succeeded ||
        dbg_out.find("HELLO_IDE_BUILD_RUN_OK") == std::string::npos) {
        std::cerr << "Real Debug sample execution failed\n";
        return 1;
    }

    // 4. 실제 Release 빌드 + 실행
    const auto rel_build = app.runPipelineCommand(core::BuildStage::build, "win-release", "sample_app",
                                                  "cmake --build build/vs --config Release --target sample_app");
    if (!rel_build || rel_build->state != core::BuildRunState::succeeded) {
        std::cerr << "Real Release build failed\n";
        return 1;
    }
    std::string rel_out;
    const auto rel_run = app.runPipelineCommand(core::BuildStage::run, "win-release", "sample_app",
                                                "build\\vs\\Release\\sample_app.exe", &rel_out);
    if (!rel_run || rel_run->state != core::BuildRunState::succeeded ||
        rel_out.find("HELLO_IDE_BUILD_RUN_OK") == std::string::npos) {
        std::cerr << "Real Release sample execution failed\n";
        return 1;
    }

    // 5. 실제 MSVC 컴파일 오류 + 소스맵 역매핑 검증 (src/app.cpp:3 -> ui/panel.gxml:1)
    const std::string app_cpp_err = "#include <iostream>\nint main() {\n    int x = undeclared_symbol_for_p15_22;\n    return x;\n}\n";
    if (!writeTextFile(temp_proj / "src" / "app.cpp", app_cpp_err)) return 1;
    const auto err_build = app.runPipelineCommand(core::BuildStage::build, "win-release", "sample_app",
                                                  "cmake --build build/vs --config Release --target sample_app");
    if (!err_build || err_build->state != core::BuildRunState::failed || err_build->error_count == 0) {
        std::cerr << "Expected structured MSVC compile error\n";
        return 1;
    }
    bool mapped_ok = false;
    for (const auto& d : app.build().diagnostics()) {
        if (d.severity == core::BuildDiagnosticSeverity::error &&
            d.mapped_source_file && *d.mapped_source_file == "ui/panel.gxml" &&
            d.mapped_source_line == 1) {
            mapped_ok = true;
            break;
        }
    }
    if (!mapped_ok) {
        std::cerr << "Compiler error source-map reverse mapping (src/app.cpp:3 -> ui/panel.gxml:1) failed\n";
        return 1;
    }

    // Output/Error List 패널 D3D12 렌더링 검증
    app.setBottomTab(BottomPanelTab::output);
    const auto list = app.buildFrame(1280.0, 720.0);
    if (!list) return 1;
    const auto out_img = app.renderer().render(
        *list, sdk::OffscreenTarget{1280, 720, sdk::Format::rgba8_unorm, {24, 26, 31, 255}});
    if (!out_img || !std::holds_alternative<sdk::OffscreenImage>(*out_img)) return 1;
    const auto& img = std::get<sdk::OffscreenImage>(*out_img);
    if (img.validation_errors && *img.validation_errors != 0) return 1;

    // 6. 실제 프로세스 취소 검증 (running -> cancelling -> cancelled)
    const auto cancelled = app.runCancellableCommand(core::BuildStage::run, "win-release",
                                                     "ping -n 10 127.0.0.1 >nul", 120);
    if (!cancelled || cancelled->state != core::BuildRunState::cancelled) {
        std::cerr << "Real process cancellation verification failed\n";
        return 1;
    }

    const auto aot_ir_bytes = fs::file_size(out_ir, ec);
    fs::remove_all(temp_proj, ec);
    std::cout << "sdk_ide_build_aot_pipeline_warp PASS"
              << " presets=" << app.build().presets().size()
              << " runs=" << app.build().runCount()
              << " aot_ir_bytes=" << aot_ir_bytes
              << " mapped_error=ui/panel.gxml:1"
              << " cancelled=true\n";
    return 0;
}

int runDapE2EVerification(bool use_warp) {
    const auto adapter_script = findDapAdapterScript();
    if (!adapter_script) {
        std::cerr << "tools/dap_adapter.py not found\n";
        return 1;
    }

    const fs::path temp_proj = fs::temp_directory_path() / "graphicsui_ide_dap_e2e_verify";
    std::error_code ec;
    fs::remove_all(temp_proj, ec);
    fs::create_directories(temp_proj / "src", ec);
    fs::create_directories(temp_proj / "build", ec);

    const std::string cmake_lists = R"(cmake_minimum_required(VERSION 3.25)
project(IdeDapTarget LANGUAGES CXX)
add_executable(debug_target src/debug_target.cpp)
if(MSVC)
  target_compile_options(debug_target PRIVATE /Zi /Od)
  target_link_options(debug_target PRIVATE /DEBUG)
endif()
)";
    const std::string target_cpp =
        "int compute(int x) {\n"
        "    int y = x + 1;\n"
        "    return y;\n"
        "}\n"
        "int main() {\n"
        "    int counter = 41;\n"
        "    int r = compute(counter);\n"
        "    return r - 42;\n"
        "}\n";
    if (!writeTextFile(temp_proj / "CMakeLists.txt", cmake_lists) ||
        !writeTextFile(temp_proj / "src" / "debug_target.cpp", target_cpp)) {
        std::cerr << "Failed to create DAP target project\n";
        return 1;
    }

    // 1. 소형 실행 파일(PDB 심볼 포함) 실제 CMake Debug 빌드
    const ProcessResult cfg = runWindowsCommand("cmake -S . -B build/vs -G \"Visual Studio 17 2022\" -A x64", temp_proj);
    const ProcessResult bld = runWindowsCommand("cmake --build build/vs --config Debug --target debug_target", temp_proj);
    const fs::path target_exe = temp_proj / "build" / "vs" / "Debug" / "debug_target.exe";
    if (!cfg.launched || cfg.exit_code != 0 || !bld.launched || bld.exit_code != 0 || !fs::is_regular_file(target_exe, ec)) {
        std::cerr << "Failed to build debug_target.exe with PDB\n";
        return 1;
    }

    NativeIdeApp app;
    if (!app.init(use_warp, false, temp_proj, "cmake --version")) {
        std::cerr << "NativeIdeApp::init failed\n";
        return 1;
    }

    // 2. Part A: Fake DAP 어댑터로 attached_external 소유권 분리(disconnect, 강제 terminate 금지) 검증
    {
        DapProcessBridge fake_dap;
        const std::string fake_cmd = "py \"" + adapter_script->string() + "\" --backend fake";
        if (!fake_dap.start(fake_cmd, temp_proj)) {
            std::cerr << "Fake DAP adapter launch failed\n";
            return 1;
        }
        const auto attach_sid = app.debugger().beginAttach("dap-fake", 12345);
        if (!attach_sid) return 1;
        const auto init_req = fake_dap.sendRequest("initialize", "{\"adapterID\":\"dap-fake\"}");
        if (!init_req || !fake_dap.waitMessage([](const std::string& m) { return m.find("\"command\":\"initialize\"") != std::string::npos && m.find("\"success\":true") != std::string::npos; }, 4000)) {
            std::cerr << "Fake DAP initialize failed\n";
            return 1;
        }
        if (!app.debugger().completeInitialize(*attach_sid)) return 1;
        if (!app.debugger().requestTerminate(*attach_sid, false)) return 1;
        const auto frames = app.debugger().takeOutboundFrames(*attach_sid);
        if (!frames) return 1;
        bool has_disconnect = false;
        for (const auto& f : *frames) {
            if (f.find("\"command\":\"disconnect\"") != std::string::npos) has_disconnect = true;
        }
        if (!has_disconnect) {
            std::cerr << "Attached external ownership must issue disconnect, not terminate\n";
            return 1;
        }
        (void)fake_dap.sendRequest("disconnect", "{}");
        (void)fake_dap.waitMessage([](const std::string& m) { return m.find("\"command\":\"disconnect\"") != std::string::npos; }, 3000);
        (void)app.debugger().finishSession(*attach_sid, 0);
        fake_dap.close();
    }

    // 3. Part B: 실제 설치된 lldb.exe 기반 DAP 어댑터로 소형 .exe 실제 디버깅 E2E
    DapProcessBridge real_dap;
    const std::string real_cmd = "py \"" + adapter_script->string() + "\" --backend auto";
    if (!real_dap.start(real_cmd, temp_proj)) {
        std::cerr << "Real DAP adapter launch failed\n";
        return 1;
    }

    const auto sid = app.debugger().beginLaunch("lldb-dap", target_exe.string());
    if (!sid) return 1;
    const auto bp_id = app.debugger().addBreakpoint("src/debug_target.cpp", 7);
    const auto watch_id = app.debugger().addWatch("counter");
    if (!bp_id || !watch_id) return 1;

    // initialize
    (void)real_dap.sendRequest("initialize", "{\"adapterID\":\"lldb-dap\"}");
    const auto init_msg = real_dap.waitMessage([](const std::string& m) {
        return m.find("\"command\":\"initialize\"") != std::string::npos && m.find("\"success\":true") != std::string::npos;
    }, 5000);
    if (!init_msg) {
        std::cerr << "Real DAP initialize failed\n";
        return 1;
    }
    const bool using_lldb = (init_msg->find("\"adapterBackend\":\"lldb\"") != std::string::npos);
    if (!app.debugger().completeInitialize(*sid)) return 1;

    // launch
    (void)real_dap.sendRequest("launch", "{\"program\":\"" + jsonEscape(target_exe.string()) + "\"}");
    if (!real_dap.waitMessage([](const std::string& m) {
            return m.find("\"command\":\"launch\"") != std::string::npos && m.find("\"success\":true") != std::string::npos;
        }, 12000)) {
        std::cerr << "Real DAP launch failed\n";
        return 1;
    }

    // setBreakpoints (line 7: int r = compute(counter); -> counter == 41)
    const fs::path src_full = temp_proj / "src" / "debug_target.cpp";
    (void)real_dap.sendRequest("setBreakpoints",
                               "{\"source\":{\"path\":\"" + jsonEscape(src_full.string()) +
                               "\"},\"breakpoints\":[{\"line\":7}]}");
    const auto bp_msg = real_dap.waitMessage([](const std::string& m) {
        return m.find("\"command\":\"setBreakpoints\"") != std::string::npos && m.find("\"verified\":true") != std::string::npos;
    }, 8000);
    if (!bp_msg) {
        std::cerr << "Real DAP setBreakpoints verification failed\n";
        return 1;
    }
    if (!app.debugger().setBreakpointVerified(*sid, *bp_id, true, 7)) return 1;

    // configurationDone -> 실제 중단점 stopped 이벤트 대기
    (void)real_dap.sendRequest("configurationDone", "{}");
    const auto stopped1 = real_dap.waitMessage([](const std::string& m) {
        return m.find("\"event\":\"stopped\"") != std::string::npos;
    }, 15000);
    if (!stopped1) {
        std::cerr << "Real DAP breakpoint stop event timeout\n";
        return 1;
    }

    // stackTrace
    (void)real_dap.sendRequest("stackTrace", "{\"threadId\":1}");
    const auto st_msg = real_dap.waitMessage([](const std::string& m) {
        return m.find("\"command\":\"stackTrace\"") != std::string::npos && m.find("main") != std::string::npos;
    }, 8000);
    if (!st_msg) {
        std::cerr << "Real DAP stackTrace failed\n";
        return 1;
    }
    const auto stop_gen = app.debugger().reportStopped(*sid, 1, "breakpoint", {{1, "main()", "src/debug_target.cpp", 7, 1}});
    if (!stop_gen) return 1;

    // evaluate watch ("counter" == "41")
    (void)real_dap.sendRequest("evaluate", "{\"expression\":\"counter\",\"frameId\":1}");
    const auto ev_msg = real_dap.waitMessage([](const std::string& m) {
        return m.find("\"command\":\"evaluate\"") != std::string::npos && m.find("\"result\":\"41\"") != std::string::npos;
    }, 8000);
    if (!ev_msg) {
        std::cerr << "Real DAP evaluate(counter == 41) failed\n";
        return 1;
    }
    if (!app.debugger().updateWatchValue(*sid, *stop_gen, *watch_id, "41", "int")) return 1;

    // Debugger 패널 D3D12 렌더링 검증 (콜스택 + 워치 41 표시)
    app.setBottomTab(BottomPanelTab::debugger);
    const auto list = app.buildFrame(1280.0, 720.0);
    if (!list) return 1;
    const auto out_img = app.renderer().render(
        *list, sdk::OffscreenTarget{1280, 720, sdk::Format::rgba8_unorm, {24, 26, 31, 255}});
    if (!out_img || !std::holds_alternative<sdk::OffscreenImage>(*out_img)) return 1;
    const auto& img = std::get<sdk::OffscreenImage>(*out_img);
    if (img.validation_errors && *img.validation_errors != 0) return 1;

    // next (step over) -> stopped(step)
    if (!app.debugger().requestStep(*sid, *stop_gen, core::DebugStepKind::step_over)) return 1;
    (void)real_dap.sendRequest("next", "{\"threadId\":1}");
    if (!real_dap.waitMessage([](const std::string& m) {
            return m.find("\"event\":\"stopped\"") != std::string::npos;
        }, 8000)) {
        std::cerr << "Real DAP step_over failed\n";
        return 1;
    }
    (void)app.debugger().reportStopped(*sid, 1, "step", {{1, "main()", "src/debug_target.cpp", 8, 1}});

    // terminate -> terminated & clean exit
    if (!app.debugger().requestTerminate(*sid)) return 1;
    (void)real_dap.sendRequest("terminate", "{}");
    if (!real_dap.waitMessage([](const std::string& m) {
            return m.find("\"event\":\"terminated\"") != std::string::npos;
        }, 8000)) {
        std::cerr << "Real DAP terminate failed\n";
        return 1;
    }
    (void)real_dap.sendRequest("disconnect", "{}");
    (void)real_dap.waitMessage([](const std::string& m) { return m.find("\"command\":\"disconnect\"") != std::string::npos; }, 3000);
    real_dap.close();
    (void)app.debugger().finishSession(*sid, 0);

    fs::remove_all(temp_proj, ec);
    std::cout << "sdk_ide_dap_e2e_warp PASS"
              << " backend=" << (using_lldb ? "lldb" : "fake")
              << " bp_verified=true"
              << " watch_counter=41"
              << " step_over=true"
              << " terminated=true\n";
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    bool verify = false;
    bool verify_build_pipeline = false;
    bool verify_dap = false;
    bool use_warp = false;
    bool legacy_poll_loop = false;
    std::uint32_t bench_idle_ms = 0;
    std::uint32_t soak_sec = 0;
    fs::path project_root = fs::current_path();
    std::string build_cmd = "cmake --version";

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--verify") verify = true;
        else if (arg == "--verify-build-pipeline") verify_build_pipeline = true;
        else if (arg == "--verify-dap") verify_dap = true;
        else if (arg == "--warp") use_warp = true;
        else if (arg == "--legacy-poll-loop") legacy_poll_loop = true;
        else if (arg == "--bench-idle-ms" && i + 1 < argc) {
            bench_idle_ms = static_cast<std::uint32_t>(std::stoul(argv[++i]));
        } else if (arg == "--soak-sec" && i + 1 < argc) {
            soak_sec = static_cast<std::uint32_t>(std::stoul(argv[++i]));
        } else if (arg == "--build-cmd" && i + 1 < argc) build_cmd = argv[++i];
        else project_root = fs::path(std::string(arg));
    }

    if (verify) return runOffscreenVerification(use_warp);
    if (verify_build_pipeline) return runBuildAotPipelineVerification(use_warp);
    if (verify_dap) return runDapE2EVerification(use_warp);
    if (soak_sec > 0) return runLongRunSoak(use_warp, project_root, build_cmd, soak_sec);
    return runInteractiveWindow(use_warp, project_root, build_cmd, bench_idle_ms, legacy_poll_loop);
}
