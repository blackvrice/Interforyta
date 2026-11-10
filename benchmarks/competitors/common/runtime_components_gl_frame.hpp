#pragma once

#include "runtime_components_frame.hpp"
#include "win32_gl.hpp"
#include <cstdint>

namespace r4 {
// A hidden drawable owns the compatibility context. A texture-backed framebuffer
// makes readback independent of the visibility or size of that drawable.
class GlCapture {
    static constexpr GLenum framebuffer = 0x8D40;
    static constexpr GLenum color_attachment = 0x8CE0;
    static constexpr GLenum complete = 0x8CD5;

    template<class Function>
    static Function load(const char* name) {
        auto proc = wglGetProcAddress(name);
        const auto address = reinterpret_cast<std::uintptr_t>(proc);
        if (address <= 3 || address == UINTPTR_MAX)
            throw std::runtime_error(std::string("R4 framebuffer entry point unavailable: ") + name);
        return reinterpret_cast<Function>(proc);
    }

    experiment::GlWindow window_{1, 1, false};
    using Names = void(APIENTRY*)(GLsizei, GLuint*);
    using Delete = void(APIENTRY*)(GLsizei, const GLuint*);
    using Bind = void(APIENTRY*)(GLenum, GLuint);
    using Attach = void(APIENTRY*)(GLenum, GLenum, GLenum, GLuint, GLint);
    using Status = GLenum(APIENTRY*)(GLenum);
    Names gen_ = load<Names>("glGenFramebuffers");
    Delete delete_ = load<Delete>("glDeleteFramebuffers");
    Bind bind_ = load<Bind>("glBindFramebuffer");
    Attach attach_ = load<Attach>("glFramebufferTexture2D");
    Status status_ = load<Status>("glCheckFramebufferStatus");
    GLuint target_ = 0;
    GLuint color_ = 0;

public:
    GlCapture() {
        gen_(1, &target_);
        glGenTextures(1, &color_);
    }
    GlCapture(const GlCapture&) = delete;
    GlCapture& operator=(const GlCapture&) = delete;
    ~GlCapture() {
        bind_(framebuffer, 0);
        glDeleteTextures(1, &color_);
        delete_(1, &target_);
    }

    void begin(int width) {
        bind_(framebuffer, target_);
        glBindTexture(GL_TEXTURE_2D, color_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, frame_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        attach_(framebuffer, color_attachment, GL_TEXTURE_2D, color_, 0);
        if (status_(framebuffer) != complete || glGetError() != GL_NO_ERROR)
            throw std::runtime_error("R4 capture framebuffer incomplete");
        glBindTexture(GL_TEXTURE_2D, 0);
        glDrawBuffer(color_attachment);
        glReadBuffer(color_attachment);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_DITHER);
        glViewport(0, 0, width, frame_height);
        glClearColor(17.f / 255, 24.f / 255, 39.f / 255, 1);
        glClear(GL_COLOR_BUFFER_BIT);
    }

    RgbFrame readback(int width) {
        auto pixels = experiment::read_gl_rgb(width, frame_height);
        bind_(framebuffer, 0);
        return {width, std::move(pixels)};
    }
};
}
