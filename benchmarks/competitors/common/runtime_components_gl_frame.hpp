#pragma once

#include "runtime_components_frame.hpp"
#include "runtime_components_observer.hpp"
#include "win32_gl.hpp"
#include <cstdint>
#include <sstream>

namespace r4 {
// A hidden drawable owns the compatibility context. A texture-backed framebuffer
// makes readback independent of the visibility or size of that drawable.
class GlCapture {
    static constexpr GLenum framebuffer = 0x8D40;
    static constexpr GLenum color_attachment = 0x8CE0;
    static constexpr GLenum complete = 0x8CD5;
    static constexpr GLenum time_elapsed = 0x88BF;
    static constexpr GLenum query_counter_bits = 0x8864;
    static constexpr GLenum query_result = 0x8866;

    template<class Function>
    static Function find(const char* name) {
        auto proc = wglGetProcAddress(name);
        const auto address = reinterpret_cast<std::uintptr_t>(proc);
        if (address <= 3 || address == UINTPTR_MAX)
            return nullptr;
        return reinterpret_cast<Function>(proc);
    }

    template<class Function>
    static Function load(const char* name) {
        const auto proc = find<Function>(name);
        if (!proc)
            throw std::runtime_error(std::string("R4 framebuffer entry point unavailable: ") + name);
        return proc;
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
    using EndQuery = void(APIENTRY*)(GLenum);
    using QueryInfo = void(APIENTRY*)(GLenum, GLenum, GLint*);
    using QueryResult = void(APIENTRY*)(GLuint, GLenum, std::uint64_t*);
    Delete delete_queries_ = nullptr;
    Bind begin_query_ = nullptr;
    EndQuery end_query_ = nullptr;
    QueryResult result_ = nullptr;
    GLuint query_ = 0;
    std::optional<GpuTiming> gpu_capability_;
    bool timing_requested_ = false;
    bool query_active_ = false;

    void initialize_timer() {
        GpuTiming timing;
        timing.status = "timer-query-unavailable";
        const auto string = [](GLenum name) {
            const auto value = glGetString(name);
            if (!value)
                throw std::runtime_error("R4 OpenGL device identity unavailable");
            return std::string(reinterpret_cast<const char*>(value));
        };
        timing.vendor = string(GL_VENDOR);
        timing.renderer = string(GL_RENDERER);
        timing.version = string(GL_VERSION);
        const auto extensions = " " + string(GL_EXTENSIONS) + " ";
        int major = 0, minor = 0;
        char separator = 0;
        std::istringstream version(timing.version);
        version >> major >> separator >> minor;
        const bool supported = (version && separator == '.' && (major > 3 || (major == 3 && minor >= 3))) ||
                               extensions.find(" GL_ARB_timer_query ") != std::string::npos;
        const auto gen_queries = find<Names>("glGenQueries");
        delete_queries_ = find<Delete>("glDeleteQueries");
        begin_query_ = find<Bind>("glBeginQuery");
        end_query_ = find<EndQuery>("glEndQuery");
        const auto query_info = find<QueryInfo>("glGetQueryiv");
        result_ = find<QueryResult>("glGetQueryObjectui64v");
        if (supported && gen_queries && delete_queries_ && begin_query_ && end_query_ && query_info && result_) {
            query_info(time_elapsed, query_counter_bits, &timing.counter_bits);
            if (glGetError() != GL_NO_ERROR || timing.counter_bits < 0 || timing.counter_bits > 64)
                throw std::runtime_error("R4 GPU timer capability query failed");
            if (timing.counter_bits > 0) {
                gen_queries(1, &query_);
                if (!query_ || glGetError() != GL_NO_ERROR)
                    throw std::runtime_error("R4 GPU timer creation failed");
            }
        }
        gpu_capability_ = std::move(timing);
    }

public:
    GlCapture() {
        gen_(1, &target_);
        glGenTextures(1, &color_);
    }
    GlCapture(const GlCapture&) = delete;
    GlCapture& operator=(const GlCapture&) = delete;
    ~GlCapture() {
        if (query_active_)
            end_query_(time_elapsed);
        if (query_)
            delete_queries_(1, &query_);
        bind_(framebuffer, 0);
        glDeleteTextures(1, &color_);
        delete_(1, &target_);
    }

    void begin(int width, bool measure_gpu = false, GlObservedCalls* calls = nullptr) {
        if (query_active_)
            throw std::runtime_error("R4 GPU query is still active");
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
        timing_requested_ = measure_gpu;
        if (measure_gpu) {
            if (!gpu_capability_)
                initialize_timer();
            if (query_) {
                const ObservedCall timer(calls ? &calls->begin : nullptr);
                begin_query_(time_elapsed, query_);
                if (glGetError() != GL_NO_ERROR)
                    throw std::runtime_error("R4 GPU query begin failed");
                query_active_ = true;
            }
        }
    }

    RgbFrame readback(int width, GlObservedCalls* calls = nullptr) {
        if (query_active_) {
            const ObservedCall timer(calls ? &calls->end : nullptr);
            end_query_(time_elapsed);
            query_active_ = false;
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("R4 GPU query end failed");
        }
        auto pixels = [&] {
            const ObservedCall timer(calls ? &calls->read_rgb : nullptr);
            return experiment::read_gl_rgb(width, frame_height);
        }();
        GpuTiming timing;
        if (timing_requested_) {
            timing = *gpu_capability_;
            if (query_) {
                std::uint64_t elapsed = 0;
                {
                    const ObservedCall timer(calls ? &calls->result : nullptr);
                    result_(query_, query_result, &elapsed);
                    if (glGetError() != GL_NO_ERROR)
                        throw std::runtime_error("R4 GPU query result failed");
                }
                timing.status = "measured";
                timing.elapsed_ns = elapsed;
            }
        }
        bind_(framebuffer, 0);
        return {width, std::move(pixels), std::move(timing)};
    }
};
}
