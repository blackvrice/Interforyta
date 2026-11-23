#pragma once

#include <array>
#include <string>

namespace nested_editor {
struct RowStyle {
    int width, height;
};

struct Properties {
    std::string prefix;
    RowStyle row;
};

Properties authored_properties();
std::array<Properties, 6> typed_revisions(const Properties& base);
}
