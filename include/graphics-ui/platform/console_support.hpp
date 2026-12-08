#pragma once

// 선택형 런타임 콘솔 연결 유틸리티다.
// Core 공개 헤더와 분리된 platform 계층 헤더로, WIN32_EXECUTABLE(콘솔 숨김) GUI 앱이
// 사용자가 --console 등을 지정했을 때만 콘솔 창을 열거나 부모 터미널에 연결할 수 있게 한다.

#include <string_view>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdio>
#include <iostream>
#endif

namespace graphics_ui::platform {

// force_console == true: 부모 콘솔에 연결하거나 새 콘솔 창을 생성해 stdout/stderr/stdin을 연결한다.
// attach_parent_for_cli == true: stdout이 파이프/파일로 리다이렉트되지 않은 경우에만 부모 터미널에 연결한다.
inline void configureConsoleForApp(bool force_console, bool attach_parent_for_cli = false) noexcept {
#if defined(_WIN32)
    if (force_console) {
        if (!AttachConsole(ATTACH_PARENT_PROCESS)) {
            AllocConsole();
        }
        FILE* fp = nullptr;
        (void)freopen_s(&fp, "CONOUT$", "w", stdout);
        (void)freopen_s(&fp, "CONOUT$", "w", stderr);
        (void)freopen_s(&fp, "CONIN$", "r", stdin);
        std::ios::sync_with_stdio(true);
        return;
    }

    if (attach_parent_for_cli) {
        const HANDLE h_out = GetStdHandle(STD_OUTPUT_HANDLE);
        const DWORD out_type = (h_out && h_out != INVALID_HANDLE_VALUE)
            ? GetFileType(h_out)
            : FILE_TYPE_UNKNOWN;
        if (out_type != FILE_TYPE_PIPE && out_type != FILE_TYPE_DISK && out_type != FILE_TYPE_CHAR) {
            if (AttachConsole(ATTACH_PARENT_PROCESS)) {
                FILE* fp = nullptr;
                (void)freopen_s(&fp, "CONOUT$", "w", stdout);
                (void)freopen_s(&fp, "CONOUT$", "w", stderr);
                std::ios::sync_with_stdio(true);
            }
        }
    }
#else
    (void)force_console;
    (void)attach_parent_for_cli;
#endif
}

// 명령줄 인자에서 --console 또는 CLI 출력 플래그(--verify, --help)를 검사해 콘솔을 구성한다.
inline bool configureConsoleFromArgs(int argc, const char* const* argv) noexcept {
    bool force_console = false;
    bool cli_mode = false;
    for (int i = 1; i < argc; ++i) {
        if (!argv[i]) continue;
        const std::string_view arg = argv[i];
        if (arg == "--console") {
            force_console = true;
        } else if (arg == "--verify" || arg == "--help" || arg == "-h") {
            cli_mode = true;
        }
    }
    configureConsoleForApp(force_console, cli_mode);
    return force_console;
}

} // namespace graphics_ui::platform
