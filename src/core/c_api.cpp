#include <graphics-ui/c_api/graphics_ui_c.h>

#include <graphics-ui/core/core.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/theme_engine.hpp>
#include <graphics-ui/core/theme_package.hpp>

#include <cstring>
#include <memory>
#include <new>

struct gui_theme_manager_t {
    std::unique_ptr<graphics_ui::core::ThemeManager> manager;
};

namespace {

gui_status_t mapError(graphics_ui::core::ErrorCode code) noexcept {
    using graphics_ui::core::ErrorCode;
    switch (code) {
        case ErrorCode::invalid_argument: return GUI_STATUS_INVALID_ARGUMENT;
        case ErrorCode::stale_handle: return GUI_STATUS_NOT_FOUND;
        case ErrorCode::wrong_thread: return GUI_STATUS_WRONG_THREAD;
        case ErrorCode::out_of_memory: return GUI_STATUS_OUT_OF_MEMORY;
        default: return GUI_STATUS_INTERNAL_ERROR;
    }
}

} // namespace

extern "C" {

uint32_t gui_c_abi_version(void) {
    return GUI_C_ABI_VERSION;
}

const char* gui_c_version_string(void) {
    static const std::string kVersion =
        std::to_string(GUI_VERSION_MAJOR) + "." +
        std::to_string(GUI_VERSION_MINOR) + "." +
        std::to_string(GUI_VERSION_PATCH);
    return kVersion.c_str();
}

gui_status_t gui_theme_manager_create(gui_theme_manager_t** out_handle) {
    if (!out_handle) return GUI_STATUS_INVALID_ARGUMENT;
    *out_handle = nullptr;
    try {
        auto mgr = graphics_ui::core::ThemeManager::create();
        if (!mgr) return mapError(mgr.error());
        auto* box = new (std::nothrow) gui_theme_manager_t{std::move(*mgr)};
        if (!box) return GUI_STATUS_OUT_OF_MEMORY;
        *out_handle = box;
        return GUI_STATUS_OK;
    } catch (const std::bad_alloc&) {
        return GUI_STATUS_OUT_OF_MEMORY;
    } catch (...) {
        return GUI_STATUS_INTERNAL_ERROR;
    }
}

void gui_theme_manager_destroy(gui_theme_manager_t* handle) {
    delete handle;
}

gui_status_t gui_theme_manager_register_official_themes(gui_theme_manager_t* handle, size_t* out_count) {
    if (!handle || !handle->manager) return GUI_STATUS_INVALID_ARGUMENT;
    try {
        auto res = graphics_ui::core::registerAllOfficialThemes(*handle->manager);
        if (!res) return mapError(res.error());
        if (out_count) *out_count = handle->manager->registeredThemeIds().size();
        return GUI_STATUS_OK;
    } catch (const std::bad_alloc&) {
        return GUI_STATUS_OUT_OF_MEMORY;
    } catch (...) {
        return GUI_STATUS_INTERNAL_ERROR;
    }
}

gui_status_t gui_theme_manager_set_theme(gui_theme_manager_t* handle, const char* theme_id) {
    if (!handle || !handle->manager || !theme_id || theme_id[0] == '\0') {
        return GUI_STATUS_INVALID_ARGUMENT;
    }
    try {
        auto res = handle->manager->setTheme(theme_id);
        if (!res) return mapError(res.error());
        return GUI_STATUS_OK;
    } catch (...) {
        return GUI_STATUS_INTERNAL_ERROR;
    }
}

gui_status_t gui_theme_manager_active_theme_id(
    const gui_theme_manager_t* handle,
    char* out_buf,
    size_t buf_cap,
    size_t* out_len) {
    if (!handle || !handle->manager) return GUI_STATUS_INVALID_ARGUMENT;
    try {
        const auto active = handle->manager->activeTheme();
        const size_t needed = active.id.size() + 1;
        if (out_len) *out_len = active.id.size();
        if (!out_buf || buf_cap < needed) return GUI_STATUS_BUFFER_TOO_SMALL;
        std::memcpy(out_buf, active.id.c_str(), needed);
        return GUI_STATUS_OK;
    } catch (...) {
        return GUI_STATUS_INTERNAL_ERROR;
    }
}

gui_status_t gui_theme_manager_export_active_aot(
    const gui_theme_manager_t* handle,
    uint8_t** out_bytes,
    size_t* out_size) {
    if (!handle || !handle->manager || !out_bytes || !out_size) return GUI_STATUS_INVALID_ARGUMENT;
    *out_bytes = nullptr;
    *out_size = 0;
    try {
        const auto active = handle->manager->activeTheme();
        auto aot = graphics_ui::core::compileThemeToBinaryAot(active);
        if (!aot) return mapError(aot.error());
        auto* raw = new (std::nothrow) uint8_t[aot->size()];
        if (!raw) return GUI_STATUS_OUT_OF_MEMORY;
        std::memcpy(raw, aot->data(), aot->size());
        *out_bytes = raw;
        *out_size = aot->size();
        return GUI_STATUS_OK;
    } catch (const std::bad_alloc&) {
        return GUI_STATUS_OUT_OF_MEMORY;
    } catch (...) {
        return GUI_STATUS_INTERNAL_ERROR;
    }
}

void gui_c_bytes_free(uint8_t* ptr) {
    delete[] ptr;
}

} // extern "C"
