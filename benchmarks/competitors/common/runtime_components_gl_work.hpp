#pragma once

#include "runtime_components_frame.hpp"
#include "win32_gl.hpp"
#include <limits>

namespace r4 {
inline void track_draw_elements(GLenum mode, GLsizei count, GLenum type, const GLvoid* indices) {
    if (renderer_work_enabled) {
        if (count < 0)
            throw std::runtime_error("R4 backend submitted a negative index count");
        ++renderer_work_counters.draw_calls;
        renderer_work_counters.submitted_indices += static_cast<std::uint64_t>(count);
    }
    glDrawElements(mode, count, type, indices);
}

inline void track_texture_payload(GLsizei width, GLsizei height, GLenum format, GLenum type, const GLvoid* pixels) {
    if (!renderer_work_enabled || !pixels)
        return;
    if (width < 0 || height < 0 || format != GL_RGBA || type != GL_UNSIGNED_BYTE)
        throw std::runtime_error("R4 backend texture payload format differs from pinned RGBA8 contract");
    const auto texels = static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height);
    if (texels > std::numeric_limits<std::uint64_t>::max() / 4)
        throw std::runtime_error("R4 backend texture payload size overflow");
    ++renderer_work_counters.texture_upload_calls;
    renderer_work_counters.texture_upload_bytes += texels * 4;
}

inline void track_tex_image_2d(GLenum target, GLint level, GLint internal_format, GLsizei width, GLsizei height,
                               GLint border, GLenum format, GLenum type, const GLvoid* pixels) {
    track_texture_payload(width, height, format, type, pixels);
    glTexImage2D(target, level, internal_format, width, height, border, format, type, pixels);
}

inline void track_tex_sub_image_2d(GLenum target, GLint level, GLint x, GLint y, GLsizei width, GLsizei height,
                                   GLenum format, GLenum type, const GLvoid* pixels) {
    track_texture_payload(width, height, format, type, pixels);
    glTexSubImage2D(target, level, x, y, width, height, format, type, pixels);
}
}
