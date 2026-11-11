#include "../common/runtime_components_gl_work.hpp"

// Instrument the pinned backend's calls while compiling its original implementation.
#define glDrawElements r4::track_draw_elements
#define glTexImage2D r4::track_tex_image_2d
#define glTexSubImage2D r4::track_tex_sub_image_2d
#include <imgui_impl_opengl2.cpp>
