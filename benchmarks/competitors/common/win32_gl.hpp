#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>
#include <algorithm>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

// Research host only. Both OpenGL competitors use their own upstream renderer.
namespace experiment {
inline void resize_owned_window(HWND window,int width,int height) {
    DWORD pid=0; GetWindowThreadProcessId(window,&pid);
    if(pid!=GetCurrentProcessId()) throw std::runtime_error("Resize requires this host's window");
    RECT rect{0,0,width,height}; AdjustWindowRect(&rect,DWORD(GetWindowLongPtrW(window,GWL_STYLE)),FALSE);
    if(!SetWindowPos(window,nullptr,0,0,rect.right-rect.left,rect.bottom-rect.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)) throw std::runtime_error("Owned window resize failed");
}
inline std::vector<unsigned char> read_gl_rgb(int width, int height) {
    const auto stride = static_cast<std::size_t>(width) * 3;
    std::vector<unsigned char> pixels(stride * height);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("GL readback failed");
    for (int y = 0; y < height / 2; ++y) {
        auto top = pixels.begin() + y * stride;
        std::swap_ranges(top, top + stride, pixels.begin() + (height - 1 - y) * stride);
    }
    return pixels;
}
inline void save_gl(const std::string& path, int width, int height) {
    const auto pixels = read_gl_rgb(width, height);
    std::ofstream f(path, std::ios::binary);
    f << "P6\n" << width << ' ' << height << "\n255\n";
    f.write(reinterpret_cast<const char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
    if (!f) throw std::runtime_error("Screenshot write failed");
}
class GlWindow {
    HWND window_{};
    HDC dc_{};
    HGLRC context_{};
    const wchar_t* class_name_ = L"GraphicsUIResearchGL";
    static LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM a, LPARAM b) {
        if (input && input(w,m,a,b)) return 1;
        if (m == WM_CLOSE) { PostQuitMessage(0); return 0; }
        return DefWindowProcW(w,m,a,b);
    }
public:
    inline static LRESULT (*input)(HWND,UINT,WPARAM,LPARAM) = nullptr;
    GlWindow(int width, int height, bool visible = true) {
        WNDCLASSW wc{};
        wc.style = CS_OWNDC; wc.lpfnWndProc = procedure; wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = class_name_; wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        if (!RegisterClassW(&wc)) throw std::runtime_error("RegisterClass failed");
        RECT rect{0,0,width,height}; AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
        window_ = CreateWindowW(class_name_, L"GraphicsUI competitor experiments", WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,wc.hInstance,nullptr);
        if (!window_) throw std::runtime_error("CreateWindow failed");
        dc_ = GetDC(window_);
        PIXELFORMATDESCRIPTOR pixel{};
        pixel.nSize = sizeof(pixel); pixel.nVersion = 1;
        pixel.dwFlags = PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;
        pixel.iPixelType = PFD_TYPE_RGBA; pixel.cColorBits = 32; pixel.cAlphaBits = 8;
        auto format = ChoosePixelFormat(dc_, &pixel);
        if (!format || !SetPixelFormat(dc_,format,&pixel)) throw std::runtime_error("Pixel format failed");
        context_ = wglCreateContext(dc_);
        if (!context_ || !wglMakeCurrent(dc_,context_)) throw std::runtime_error("OpenGL context failed");
        if (visible) ShowWindow(window_, SW_SHOW);
    }
    ~GlWindow() {
        wglMakeCurrent(nullptr,nullptr);
        if (context_) wglDeleteContext(context_);
        if (dc_) ReleaseDC(window_, dc_);
        if (window_) DestroyWindow(window_);
        UnregisterClassW(class_name_,GetModuleHandleW(nullptr));
    }
    HWND native() const { return window_; }
    void resize(int width,int height) { resize_owned_window(window_,width,height); }
    bool poll() {
        MSG m{};
        while (PeekMessageW(&m,nullptr,0,0,PM_REMOVE)) {
            if (m.message == WM_QUIT) return false;
            TranslateMessage(&m); DispatchMessageW(&m);
        }
        return true;
    }
    void size(int& w, int& h) const { RECT r{}; GetClientRect(window_,&r); w=r.right; h=r.bottom; }
    void present() { SwapBuffers(dc_); }
};
}
