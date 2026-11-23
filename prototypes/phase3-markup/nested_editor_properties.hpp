#pragma once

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
}
