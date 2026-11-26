#pragma once

#include "timeline.hpp"

#include <graphics-ui/core/render.hpp>

#include <filesystem>

namespace graphics_ui::example::media_editor {

inline constexpr int fixture_width = 96, fixture_height = 64;

[[nodiscard]] core::RenderColor fixtureColor(Frame frame, bool right, bool bottom);
void encodeVideoFixture(const std::filesystem::path& file);

} // namespace graphics_ui::example::media_editor
