// P33-02: Linux Native 플랫폼 통합 구현체 (X11/Wayland/XDG Portal/IBus·Fcitx/AT-SPI/Fontconfig).
// 외부 무거운 GUI 툴킷 의존 없이 표준 POSIX + XDG/D-Bus/CLI 런타임 프로브 및 안전한 fork/execvp로 동작한다.
// 셸 인젝션 방지(execvp 직접 호출), FD_CLOEXEC, SIGPIPE 무시, poll() 타임아웃 및 자식 프로세스 회수를 보장한다.

#include <graphics-ui/platform/linux_native_services.hpp>

#if defined(__linux__)

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <poll.h>
#include <sstream>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace graphics_ui::platform {
namespace {

std::string getEnvStr(const char* name) {
    const char* v = std::getenv(name);
    return v ? std::string(v) : std::string{};
}

std::string toLowerAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

bool executableExistsInPath(std::string_view bin_name) {
    if (bin_name.empty()) return false;
    const std::string path_env = getEnvStr("PATH");
    std::size_t start = 0;
    while (start <= path_env.size()) {
        const std::size_t colon = path_env.find(':', start);
        const std::string dir = (colon == std::string::npos)
            ? path_env.substr(start)
            : path_env.substr(start, colon - start);
        if (!dir.empty()) {
            const std::filesystem::path candidate = std::filesystem::path(dir) / std::string(bin_name);
            if (::access(candidate.c_str(), X_OK) == 0) {
                return true;
            }
        }
        if (colon == std::string::npos) break;
        start = colon + 1;
    }
    return false;
}

struct ProcessCapture {
    int exit_code{-1};
    std::string stdout_text;
    bool timed_out{false};
};

bool createCloexecPipe(int fds[2]) {
    if (::pipe(fds) != 0) return false;
    for (int i = 0; i < 2; ++i) {
        const int flags = ::fcntl(fds[i], F_GETFD);
        if (flags >= 0) {
            (void)::fcntl(fds[i], F_SETFD, flags | FD_CLOEXEC);
        }
    }
    return true;
}

void setNonBlocking(int fd) {
    const int flags = ::fcntl(fd, F_GETFL);
    if (flags >= 0) {
        (void)::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
}

// 셸을 거치지 않고 fork/execvp로 안전하게 외부 도구를 실행한다.
// 타임아웃 초과 시 SIGKILL 후 waitpid로 좀비를 완전히 회수하고, SIGPIPE로 프로세스가 죽지 않도록 보호한다.
core::Result<ProcessCapture> runProcessCapture(
    const std::vector<std::string>& args,
    std::string_view stdin_payload = {},
    int timeout_ms = 5000) {
    if (args.empty()) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }

    int out_pipe[2]{-1, -1};
    int in_pipe[2]{-1, -1};
    if (!createCloexecPipe(out_pipe)) {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
    if (!stdin_payload.empty() && !createCloexecPipe(in_pipe)) {
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    const pid_t pid = ::fork();
    if (pid < 0) {
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        if (!stdin_payload.empty()) {
            ::close(in_pipe[0]);
            ::close(in_pipe[1]);
        }
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    if (pid == 0) {
        ::dup2(out_pipe[1], STDOUT_FILENO);
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        if (!stdin_payload.empty()) {
            ::dup2(in_pipe[0], STDIN_FILENO);
            ::close(in_pipe[0]);
            ::close(in_pipe[1]);
        }
        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (const auto& a : args) {
            argv.push_back(const_cast<char*>(a.c_str()));
        }
        argv.push_back(nullptr);
        ::execvp(argv[0], argv.data());
        _exit(127);
    }

    ::close(out_pipe[1]);
    setNonBlocking(out_pipe[0]);
    if (!stdin_payload.empty()) {
        ::close(in_pipe[0]);
        setNonBlocking(in_pipe[1]);
    }

    // SIGPIPE 일시 무시(파이프 조기 종료 시 프로세스 크래시 방지).
    struct sigaction ignore_act{};
    struct sigaction prev_act{};
    ignore_act.sa_handler = SIG_IGN;
    (void)::sigaction(SIGPIPE, &ignore_act, &prev_act);

    ProcessCapture cap{};
    std::size_t write_offset = 0;
    bool in_open = !stdin_payload.empty();
    bool out_open = true;
    constexpr std::size_t kMaxCaptureBytes = 4u * 1024u * 1024u;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);

    while (in_open || out_open) {
        const auto now = std::chrono::steady_clock::now();
        int remain_ms = 0;
        if (timeout_ms > 0) {
            if (now >= deadline) {
                cap.timed_out = true;
                break;
            }
            remain_ms = static_cast<int>(
                std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
            if (remain_ms < 1) remain_ms = 1;
        } else {
            remain_ms = -1;
        }

        struct pollfd pfds[2]{};
        nfds_t nfds = 0;
        int out_idx = -1;
        int in_idx = -1;
        if (out_open) {
            out_idx = static_cast<int>(nfds);
            pfds[nfds].fd = out_pipe[0];
            pfds[nfds].events = POLLIN;
            ++nfds;
        }
        if (in_open) {
            in_idx = static_cast<int>(nfds);
            pfds[nfds].fd = in_pipe[1];
            pfds[nfds].events = POLLOUT;
            ++nfds;
        }

        const int pr = ::poll(pfds, nfds, remain_ms);
        if (pr < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (pr == 0) {
            cap.timed_out = true;
            break;
        }

        if (out_idx >= 0 && (pfds[out_idx].revents & (POLLIN | POLLHUP | POLLERR))) {
            char buf[4096];
            for (;;) {
                const ssize_t n = ::read(out_pipe[0], buf, sizeof(buf));
                if (n > 0) {
                    if (cap.stdout_text.size() < kMaxCaptureBytes) {
                        const std::size_t take = std::min<std::size_t>(
                            static_cast<std::size_t>(n), kMaxCaptureBytes - cap.stdout_text.size());
                        cap.stdout_text.append(buf, take);
                    }
                } else if (n == 0) {
                    out_open = false;
                    break;
                } else {
                    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                    out_open = false;
                    break;
                }
            }
        }

        if (in_idx >= 0 && (pfds[in_idx].revents & (POLLOUT | POLLERR | POLLHUP))) {
            while (write_offset < stdin_payload.size()) {
                const ssize_t n = ::write(
                    in_pipe[1],
                    stdin_payload.data() + write_offset,
                    stdin_payload.size() - write_offset);
                if (n > 0) {
                    write_offset += static_cast<std::size_t>(n);
                } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                    break;
                } else {
                    in_open = false;
                    break;
                }
            }
            if (write_offset >= stdin_payload.size()) {
                in_open = false;
            }
            if (!in_open) {
                ::close(in_pipe[1]);
                in_pipe[1] = -1;
            }
        }
    }

    (void)::sigaction(SIGPIPE, &prev_act, nullptr);

    if (out_pipe[0] >= 0) ::close(out_pipe[0]);
    if (in_pipe[1] >= 0) ::close(in_pipe[1]);

    if (cap.timed_out) {
        (void)::kill(pid, SIGKILL);
    }

    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    if (cap.timed_out) {
        return std::unexpected(core::ErrorCode::busy);
    }
    cap.exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    return cap;
}

bool isWaylandSocketReachable() {
    const std::string wd = getEnvStr("WAYLAND_DISPLAY");
    const std::string xdg_rt = getEnvStr("XDG_RUNTIME_DIR");
    if (wd.empty() || xdg_rt.empty()) return false;
    const std::filesystem::path sock = (wd.front() == '/')
        ? std::filesystem::path(wd)
        : (std::filesystem::path(xdg_rt) / wd);
    struct stat st{};
    return ::stat(sock.c_str(), &st) == 0 && S_ISSOCK(st.st_mode);
}

bool isX11DisplayReachable() {
    return !getEnvStr("DISPLAY").empty();
}

std::string detectImFramework() {
    for (const char* var : {"GTK_IM_MODULE", "QT_IM_MODULE", "XMODIFIERS"}) {
        const std::string lower = toLowerAscii(getEnvStr(var));
        if (lower.find("fcitx5") != std::string::npos) return "fcitx5";
        if (lower.find("fcitx") != std::string::npos) return "fcitx";
        if (lower.find("ibus") != std::string::npos) return "ibus";
        if (lower.find("xim") != std::string::npos) return "xim";
    }
    return {};
}

bool isDarkThemeHeuristic() {
    const std::string gtk_theme = toLowerAscii(getEnvStr("GTK_THEME"));
    if (gtk_theme.find("dark") != std::string::npos) return true;

    if (!getEnvStr("DBUS_SESSION_BUS_ADDRESS").empty() && executableExistsInPath("gdbus")) {
        auto res = runProcessCapture({
            "gdbus", "call", "--session",
            "--dest", "org.freedesktop.portal.Desktop",
            "--object-path", "/org/freedesktop/portal/desktop",
            "--method", "org.freedesktop.portal.Settings.Read",
            "org.freedesktop.appearance", "color-scheme"
        }, {}, 2000);
        if (res.has_value() && res->exit_code == 0) {
            if (res->stdout_text.find("uint32 1") != std::string::npos) return true;
            if (res->stdout_text.find("uint32 2") != std::string::npos) return false;
        }
    }

    const std::string home = getEnvStr("HOME");
    if (!home.empty()) {
        std::ifstream ifs(std::filesystem::path(home) / ".config" / "gtk-3.0" / "settings.ini");
        std::string line;
        while (std::getline(ifs, line)) {
            const std::string lower = toLowerAscii(line);
            if (lower.find("gtk-application-prefer-dark-theme") != std::string::npos &&
                (lower.find("=1") != std::string::npos || lower.find("=true") != std::string::npos)) {
                return true;
            }
        }
    }
    return false;
}

class LinuxPlatformIntegrationBackendImpl final : public core::PlatformIntegrationBackend {
public:
    core::PlatformCapabilities capabilities() const noexcept override {
        const auto env = detectLinuxDesktopEnvironment();
        core::PlatformCapabilities caps{};
        caps.clipboard = env.clipboard_tool_available;
        caps.os_file_drag_drop = (env.display_server == LinuxDisplayServer::x11 ||
                                  env.display_server == LinuxDisplayServer::wayland);
        caps.system_tray = env.dbus_session_available;
        caps.system_notification = env.notify_send_available || env.dbus_session_available;
        caps.native_menu = (env.display_server != LinuxDisplayServer::headless);
        caps.global_hotkey = false; // Wayland/XDG 보안 정책상 전역 핫키는 Portal 명시 동의 경로 필요
        caps.file_association = executableExistsInPath("xdg-mime");
        caps.uri_scheme = executableExistsInPath("xdg-mime");
        caps.open_url = env.xdg_open_available;
        caps.open_file = env.xdg_open_available;
        caps.reveal_in_file_manager = env.xdg_open_available || env.dbus_session_available;
        caps.standard_paths = true;
        caps.system_theme_detection = true;
        caps.system_locale_detection = true;
        caps.system_font_detection = env.fontconfig_available;
        return caps;
    }

    core::Result<std::string> standardPath(core::StandardPathKind kind) const override {
        const std::string home = getEnvStr("HOME");
        if (home.empty() && kind != core::StandardPathKind::temp) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        switch (kind) {
        case core::StandardPathKind::home:
            return home;
        case core::StandardPathKind::config: {
            const std::string xdg = getEnvStr("XDG_CONFIG_HOME");
            return xdg.empty() ? (std::filesystem::path(home) / ".config").string() : xdg;
        }
        case core::StandardPathKind::cache: {
            const std::string xdg = getEnvStr("XDG_CACHE_HOME");
            return xdg.empty() ? (std::filesystem::path(home) / ".cache").string() : xdg;
        }
        case core::StandardPathKind::documents:
            return (std::filesystem::path(home) / "Documents").string();
        case core::StandardPathKind::downloads:
            return (std::filesystem::path(home) / "Downloads").string();
        case core::StandardPathKind::temp: {
            const std::string tmp = getEnvStr("TMPDIR");
            return tmp.empty() ? std::string("/tmp") : tmp;
        }
        }
        return std::unexpected(core::ErrorCode::invalid_argument);
    }

    core::Result<core::SystemThemeSnapshot> detectSystemTheme() const override {
        core::SystemThemeSnapshot snap{};
        const auto env = detectLinuxDesktopEnvironment();
        snap.os = (env.desktop_env == LinuxDesktopEnvironment::gnome) ? core::HostOsKind::linux_gnome
                : (env.desktop_env == LinuxDesktopEnvironment::kde)   ? core::HostOsKind::linux_kde
                                                                      : core::HostOsKind::linux_other;
        snap.prefer_dark = isDarkThemeHeuristic();
        const std::string gtk = toLowerAscii(getEnvStr("GTK_THEME"));
        snap.high_contrast = (gtk.find("highcontrast") != std::string::npos);
        snap.reduced_motion = false;
        snap.dpi_scale = 1.0;
        const std::string gdk_scale = getEnvStr("GDK_SCALE");
        if (!gdk_scale.empty()) {
            const double parsed = std::atof(gdk_scale.c_str());
            if (parsed >= 1.0 && parsed <= 4.0) snap.dpi_scale = parsed;
        }
        return snap;
    }

    core::Result<std::string> detectSystemLocale() const override {
        std::string loc = getEnvStr("LC_ALL");
        if (loc.empty()) loc = getEnvStr("LANG");
        if (loc.empty()) return std::string("en-US");
        const std::size_t dot = loc.find('.');
        if (dot != std::string::npos) loc.resize(dot);
        std::replace(loc.begin(), loc.end(), '_', '-');
        return loc;
    }

    core::Result<std::vector<std::string>> enumerateSystemFonts() const override {
        if (!executableExistsInPath("fc-list")) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        auto res = runProcessCapture({"fc-list", ":", "family"}, {}, 5000);
        if (!res.has_value() || res->exit_code != 0) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        std::vector<std::string> families;
        std::istringstream iss(res->stdout_text);
        std::string line;
        while (std::getline(iss, line)) {
            const std::size_t comma = line.find(',');
            if (comma != std::string::npos) line.resize(comma);
            while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
            std::size_t first = 0;
            while (first < line.size() && std::isspace(static_cast<unsigned char>(line[first]))) ++first;
            if (first > 0) line.erase(0, first);
            if (!line.empty()) families.push_back(std::move(line));
        }
        std::sort(families.begin(), families.end());
        families.erase(std::unique(families.begin(), families.end()), families.end());
        return families;
    }

    core::Result<void> openUrl(std::string_view url) override {
        if (!executableExistsInPath("xdg-open")) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        auto res = runProcessCapture({"xdg-open", std::string(url)}, {}, 5000);
        if (!res.has_value() || res->exit_code != 0) {
            return std::unexpected(core::ErrorCode::evaluation_failed);
        }
        return {};
    }

    core::Result<void> openFile(std::string_view path) override {
        return openUrl(path);
    }

    core::Result<void> revealInFileManager(std::string_view path) override {
        const std::filesystem::path p(path);
        const std::filesystem::path parent = p.has_parent_path() ? p.parent_path() : p;
        return openUrl(parent.string());
    }

    core::Result<void> showNotification(const core::SystemNotificationSpec& spec) override {
        if (executableExistsInPath("notify-send")) {
            auto res = runProcessCapture({"notify-send", spec.title, spec.body}, {}, 3000);
            if (res.has_value() && res->exit_code == 0) return {};
        }
        if (!getEnvStr("DBUS_SESSION_BUS_ADDRESS").empty() && executableExistsInPath("gdbus")) {
            auto res = runProcessCapture({
                "gdbus", "call", "--session",
                "--dest", "org.freedesktop.Notifications",
                "--object-path", "/org/freedesktop/Notifications",
                "--method", "org.freedesktop.Notifications.Notify",
                "GraphicsUI", "0", "", spec.title, spec.body, "[]", "{}", "5000"
            }, {}, 3000);
            if (res.has_value() && res->exit_code == 0) return {};
        }
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    core::Result<void> registerGlobalHotkey(std::uint32_t, core::KeyChord) override {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    core::Result<void> unregisterGlobalHotkey(std::uint32_t) override {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
};

class LinuxPortalFileDialogHostImpl final : public core::NativeFileDialogHost {
public:
    core::Result<core::NativeFileDialogResult> showDialog(const core::NativeFileDialogSpec& spec) override {
        const auto valid = core::validateFileDialogSpec(spec);
        if (!valid.has_value()) return std::unexpected(valid.error());

        // 1. Zenity 경로 (GTK / GNOME / Portal 통합 지원)
        if (executableExistsInPath("zenity")) {
            std::vector<std::string> args{"zenity", "--file-selection"};
            if (!spec.title.empty()) args.push_back("--title=" + spec.title);
            if (!spec.initial_directory.empty()) {
                std::string fname = spec.initial_directory;
                if (!spec.default_file_name.empty()) {
                    fname = (std::filesystem::path(fname) / spec.default_file_name).string();
                }
                args.push_back("--filename=" + fname);
            }
            if (spec.kind == core::FileDialogKind::save_file) {
                args.push_back("--save");
                if (spec.confirm_overwrite) args.push_back("--confirm-overwrite");
            } else if (spec.kind == core::FileDialogKind::select_folder) {
                args.push_back("--directory");
            } else if (spec.kind == core::FileDialogKind::open_multiple_files) {
                args.push_back("--multiple");
                args.push_back("--separator=\n");
            }
            for (const auto& f : spec.filters) {
                std::string filter_arg = f.label + " |";
                for (const auto& pat : f.patterns) filter_arg += " " + pat;
                args.push_back("--file-filter=" + filter_arg);
            }

            // 대화형 다이얼로그이므로 타임아웃 없이 사용자 입력 대기 (0 = 무제한).
            auto res = runProcessCapture(args, {}, 0);
            if (!res.has_value()) return std::unexpected(res.error());
            return parseLinesResult(res->exit_code, res->stdout_text);
        }

        // 2. KDialog 폴백 경로 (KDE Plasma)
        if (executableExistsInPath("kdialog")) {
            std::vector<std::string> args{"kdialog"};
            if (!spec.title.empty()) {
                args.push_back("--title");
                args.push_back(spec.title);
            }
            if (spec.kind == core::FileDialogKind::save_file) {
                args.push_back("--getsavefilename");
            } else if (spec.kind == core::FileDialogKind::select_folder) {
                args.push_back("--getexistingdirectory");
            } else if (spec.kind == core::FileDialogKind::open_multiple_files) {
                args.push_back("--getopenfilename");
                args.push_back("--multiple");
                args.push_back("--separate-output");
            } else {
                args.push_back("--getopenfilename");
            }
            args.push_back(spec.initial_directory.empty() ? "." : spec.initial_directory);
            if (spec.kind != core::FileDialogKind::select_folder && !spec.filters.empty()) {
                std::string kfilter;
                for (std::size_t i = 0; i < spec.filters.size(); ++i) {
                    if (i > 0) kfilter += "\n";
                    kfilter += spec.filters[i].label + " (";
                    for (std::size_t j = 0; j < spec.filters[i].patterns.size(); ++j) {
                        if (j > 0) kfilter += " ";
                        kfilter += spec.filters[i].patterns[j];
                    }
                    kfilter += ")";
                }
                args.push_back(kfilter);
            }
            auto res = runProcessCapture(args, {}, 0);
            if (!res.has_value()) return std::unexpected(res.error());
            return parseLinesResult(res->exit_code, res->stdout_text);
        }

        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

private:
    static core::NativeFileDialogResult parseLinesResult(int exit_code, const std::string& stdout_text) {
        core::NativeFileDialogResult out{};
        if (exit_code != 0) {
            out.status = core::NativeFileDialogStatus::cancelled;
            return out;
        }
        std::istringstream iss(stdout_text);
        std::string line;
        while (std::getline(iss, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) out.paths.push_back(line);
        }
        out.status = out.paths.empty()
            ? core::NativeFileDialogStatus::cancelled
            : core::NativeFileDialogStatus::selected;
        return out;
    }
};

} // namespace

LinuxEnvironmentSnapshot detectLinuxDesktopEnvironment() {
    LinuxEnvironmentSnapshot snap{};
    snap.raw_desktop_env = getEnvStr("XDG_CURRENT_DESKTOP");
    if (snap.raw_desktop_env.empty()) snap.raw_desktop_env = getEnvStr("DESKTOP_SESSION");
    snap.raw_session_type = getEnvStr("XDG_SESSION_TYPE");

    const std::string de_lower = toLowerAscii(snap.raw_desktop_env);
    if (de_lower.find("gnome") != std::string::npos || de_lower.find("ubuntu") != std::string::npos) {
        snap.desktop_env = LinuxDesktopEnvironment::gnome;
    } else if (de_lower.find("kde") != std::string::npos || de_lower.find("plasma") != std::string::npos) {
        snap.desktop_env = LinuxDesktopEnvironment::kde;
    } else if (de_lower.find("xfce") != std::string::npos) {
        snap.desktop_env = LinuxDesktopEnvironment::xfce;
    } else if (de_lower.find("sway") != std::string::npos) {
        snap.desktop_env = LinuxDesktopEnvironment::sway;
    } else if (de_lower.find("hyprland") != std::string::npos) {
        snap.desktop_env = LinuxDesktopEnvironment::hyprland;
    } else if (de_lower.find("wlroots") != std::string::npos) {
        snap.desktop_env = LinuxDesktopEnvironment::wlroots;
    } else if (!de_lower.empty()) {
        snap.desktop_env = LinuxDesktopEnvironment::other;
    }

    const std::string sess_lower = toLowerAscii(snap.raw_session_type);
    if (sess_lower == "wayland" || isWaylandSocketReachable()) {
        snap.display_server = LinuxDisplayServer::wayland;
    } else if (sess_lower == "x11" || isX11DisplayReachable()) {
        snap.display_server = LinuxDisplayServer::x11;
    } else {
        snap.display_server = LinuxDisplayServer::headless;
    }

    snap.im_framework = detectImFramework();
    snap.dbus_session_available = !getEnvStr("DBUS_SESSION_BUS_ADDRESS").empty();
    snap.xdg_portal_available = snap.dbus_session_available &&
        (executableExistsInPath("gdbus") || executableExistsInPath("dbus-send"));
    snap.at_spi_bus_available = snap.dbus_session_available &&
        (!getEnvStr("AT_SPI_BUS_ADDRESS").empty() ||
         std::filesystem::exists("/usr/libexec/at-spi-bus-launcher") ||
         std::filesystem::exists("/usr/lib/at-spi2-core/at-spi-bus-launcher"));
    snap.xdg_open_available = executableExistsInPath("xdg-open");
    snap.notify_send_available = executableExistsInPath("notify-send");
    snap.fontconfig_available = executableExistsInPath("fc-list");
    snap.clipboard_tool_available =
        (snap.display_server == LinuxDisplayServer::wayland &&
         executableExistsInPath("wl-copy") && executableExistsInPath("wl-paste")) ||
        executableExistsInPath("xclip") || executableExistsInPath("xsel");
    return snap;
}

std::shared_ptr<core::PlatformIntegrationBackend> createLinuxPlatformIntegrationBackend() {
    return std::make_shared<LinuxPlatformIntegrationBackendImpl>();
}

std::shared_ptr<core::NativeFileDialogHost> createLinuxPortalFileDialogHost() {
    return std::make_shared<LinuxPortalFileDialogHostImpl>();
}

core::Result<LinuxFileDialogProbeReport> probeLinuxPortalFileDialogConfiguration(
    const core::NativeFileDialogSpec& spec) {
    const auto valid = core::validateFileDialogSpec(spec);
    if (!valid.has_value()) return std::unexpected(valid.error());

    const auto env = detectLinuxDesktopEnvironment();
    LinuxFileDialogProbeReport report{};
    report.spec_valid = true;
    report.portal_backend_available = env.xdg_portal_available;
    report.zenity_available = executableExistsInPath("zenity");
    report.kdialog_available = executableExistsInPath("kdialog");
    report.normalized_filter_count = static_cast<std::uint32_t>(spec.filters.size());
    if (report.portal_backend_available) {
        report.selected_backend = "xdg-desktop-portal";
    } else if (report.zenity_available) {
        report.selected_backend = "zenity";
    } else if (report.kdialog_available) {
        report.selected_backend = "kdialog";
    } else {
        report.selected_backend = "none";
    }
    return report;
}

core::Result<LinuxNativeUiServicesProbeReport> probeLinuxNativeUiServices() {
    LinuxNativeUiServicesProbeReport rep{};
    rep.env = detectLinuxDesktopEnvironment();
    rep.wayland_socket_reachable = isWaylandSocketReachable();
    rep.x11_display_reachable = isX11DisplayReachable();
    rep.ime_env_configured = !rep.env.im_framework.empty();
    rep.at_spi_accessible = rep.env.at_spi_bus_available;
    rep.clipboard_supported = rep.env.clipboard_tool_available;
    return rep;
}

core::Result<std::string> readLinuxClipboardUtf8() {
    const auto env = detectLinuxDesktopEnvironment();
    if (env.display_server == LinuxDisplayServer::wayland && executableExistsInPath("wl-paste")) {
        auto res = runProcessCapture({"wl-paste", "--no-newline"}, {}, 3000);
        if (res.has_value() && res->exit_code == 0) return res->stdout_text;
    }
    if (executableExistsInPath("xclip")) {
        auto res = runProcessCapture({"xclip", "-o", "-selection", "clipboard"}, {}, 3000);
        if (res.has_value() && res->exit_code == 0) return res->stdout_text;
    }
    if (executableExistsInPath("xsel")) {
        auto res = runProcessCapture({"xsel", "--clipboard", "--output"}, {}, 3000);
        if (res.has_value() && res->exit_code == 0) return res->stdout_text;
    }
    return std::unexpected(core::ErrorCode::evaluation_failed);
}

core::Result<void> writeLinuxClipboardUtf8(std::string_view utf8_text) {
    const auto env = detectLinuxDesktopEnvironment();
    if (env.display_server == LinuxDisplayServer::wayland && executableExistsInPath("wl-copy")) {
        auto res = runProcessCapture({"wl-copy"}, utf8_text, 3000);
        if (res.has_value() && res->exit_code == 0) return {};
    }
    if (executableExistsInPath("xclip")) {
        auto res = runProcessCapture({"xclip", "-i", "-selection", "clipboard"}, utf8_text, 3000);
        if (res.has_value() && res->exit_code == 0) return {};
    }
    if (executableExistsInPath("xsel")) {
        auto res = runProcessCapture({"xsel", "--clipboard", "--input"}, utf8_text, 3000);
        if (res.has_value() && res->exit_code == 0) return {};
    }
    return std::unexpected(core::ErrorCode::evaluation_failed);
}

} // namespace graphics_ui::platform

#endif // defined(__linux__)
