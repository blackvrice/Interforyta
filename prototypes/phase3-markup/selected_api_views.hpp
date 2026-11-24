#pragma once

#include "../declarative-dsl/language.hpp"

namespace selected_api {
namespace dsl = graphics_ui::declarative_dsl;

dsl::Program settings_document();
dsl::Program dashboard_document();
dsl::Program editor_document();
}
