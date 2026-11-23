#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
void check(bool condition, const char* operation) {
    if (!condition)
        throw std::runtime_error(std::string(operation) + " failed, Win32 error " + std::to_string(GetLastError()));
}

struct Handle {
    HANDLE value;
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};

struct Desktop {
    HDESK previous = GetThreadDesktop(GetCurrentThreadId());
    std::wstring name = L"GraphicsUIR4Test-" + std::to_wstring(GetCurrentProcessId());
    HDESK value = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);

    ~Desktop() {
        if (value) {
            SetThreadDesktop(previous);
            CloseDesktop(value);
        }
    }
};

struct Child {
    PROCESS_INFORMATION process{};
    ~Child() {
        if (process.hProcess) {
            if (WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT) {
                TerminateProcess(process.hProcess, 1);
                WaitForSingleObject(process.hProcess, 5000);
            }
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
        }
    }
};

struct Search {
    DWORD pid;
    std::wstring title_part;
    HWND found = nullptr;
};

struct Step {
    const wchar_t* operation;
    WPARAM key;
};

BOOL CALLBACK find_preview(HWND window, LPARAM data) {
    auto& search = *reinterpret_cast<Search*>(data);
    DWORD owner = 0;
    GetWindowThreadProcessId(window, &owner);
    if (owner != search.pid || !IsWindowVisible(window))
        return TRUE;
    wchar_t window_class[64]{};
    wchar_t title[200]{};
    if (GetClassNameW(window, window_class, 64) && std::wstring_view(window_class) == L"GraphicsUIR4Preview" &&
        GetWindowTextW(window, title, 200) && std::wstring_view(title).find(search.title_part) != std::wstring_view::npos) {
        search.found = window;
        return FALSE;
    }
    return TRUE;
}
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 4) {
        std::cerr << "Usage: runtime_preview_isolated <R4 host executable> <new stdout file> <new stderr file>\n";
        return 2;
    }
    try {
        Desktop desktop;
        check(desktop.value != nullptr, "Create isolated preview desktop");
        SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        Handle output{CreateFileW(argv[2], GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr)};
        check(output.value != INVALID_HANDLE_VALUE, "Open preview stdout");
        Handle errors{CreateFileW(argv[3], GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr)};
        check(errors.value != INVALID_HANDLE_VALUE, "Open preview stderr");
        Handle input{CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr)};
        check(input.value != INVALID_HANDLE_VALUE, "Open empty preview stdin");

        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        startup.lpDesktop = desktop.name.data();
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = input.value;
        startup.hStdOutput = output.value;
        startup.hStdError = errors.value;
        std::wstring command = L"\"" + std::wstring(argv[1]) + L"\" 100 --preview";
        Child child;
        check(CreateProcessW(argv[1], command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
                             &startup, &child.process) != FALSE, "Start R4 preview on isolated desktop");
        check(SetThreadDesktop(desktop.value) != FALSE, "Attach controller to isolated preview desktop");

        constexpr std::array steps{Step{L"create", VK_SPACE}, Step{L"narrow_layout", VK_RETURN},
                                   Step{L"state_update", VK_RIGHT}, Step{L"destroy", VK_ESCAPE}};
        constexpr LPARAM previous_key_down = LPARAM{1} << 30;
        for (const auto& step : steps) {
            Search search{child.process.dwProcessId, L" | " + std::wstring(step.operation) + L" | 100 cards"};
            const auto deadline = GetTickCount64() + 15000;
            while (!search.found && GetTickCount64() < deadline) {
                if (WaitForSingleObject(child.process.hProcess, 0) != WAIT_TIMEOUT)
                    throw std::runtime_error("R4 host exited before the expected preview stage");
                EnumDesktopWindows(desktop.value, find_preview, reinterpret_cast<LPARAM>(&search));
                if (!search.found)
                    Sleep(10);
            }
            if (!search.found)
                throw std::runtime_error("R4 isolated preview stage timed out");
            const auto repeated_key = step.key == VK_SPACE ? VK_RETURN : VK_SPACE;
            check(PostMessageW(search.found, WM_KEYDOWN, 'A', 1) != FALSE &&
                  PostMessageW(search.found, WM_KEYDOWN, repeated_key, previous_key_down | 1) != FALSE &&
                  PostMessageW(search.found, WM_KEYDOWN, step.key, 1) != FALSE, "Send isolated preview key sequence");
        }
        if (WaitForSingleObject(child.process.hProcess, 15000) != WAIT_OBJECT_0)
            throw std::runtime_error("R4 isolated preview exit timed out");
        DWORD code = 0;
        check(GetExitCodeProcess(child.process.hProcess, &code) != FALSE, "Read preview exit code");
        return code == 0 ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
