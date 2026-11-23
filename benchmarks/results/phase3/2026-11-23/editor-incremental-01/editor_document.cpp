#include "editor_document.hpp"

namespace editor_study {
namespace pc = graphics_ui::prototype_contract;

Document authored_editor() {
    return {
        {"editor.root", "canvas", {}, "", "", ""},
        {"editor.explorer", "label", pc::Rect{16, 16, 180, 32}, "", "", "Explorer"},
        {"editor.select-camera", "button", pc::Rect{16, 64, 180, 32}, "", "select_camera", "Camera"},
        {"editor.viewport", "label", pc::Rect{228, 24, 480, 488}, "", "", "Viewport"},
        {"editor.inspector", "label", pc::Rect{732, 16, 212, 32}, "selected", "", "검사기 & \"선택\": "},
    };
}
}
