#pragma once

#include "recording.hpp"

#include <optional>

namespace editor_study {

struct Node {
    std::string id, role;
    std::optional<graphics_ui::prototype_contract::Rect> bounds;
    std::string binding, action, text;
};

using Document = std::vector<Node>;
Document authored_editor();
}
