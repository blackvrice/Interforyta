#include "nested_editor_properties.hpp"

namespace nested_editor {
Properties authored_properties() {
    return {"Selected: ", {224, 32}};
}

std::array<Properties, 6> typed_revisions(const Properties& base) {
    const std::string prefix = "Inspect: ";
    constexpr RowStyle expanded{272, 40};
    return {{base, {prefix, base.row}, {base.prefix, expanded}, {prefix, expanded}, {prefix, {0, 40}}, {prefix, base.row}}};
}
}
