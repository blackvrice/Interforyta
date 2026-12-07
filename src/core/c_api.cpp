#include <graphics-ui/c_api/graphics_ui_c.h>

#include <graphics-ui/core/core.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/theme_engine.hpp>
#include <graphics-ui/core/theme_package.hpp>

#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <thread>

struct gui_theme_manager_t {
    std::unique_ptr<graphics_ui::core::ThemeManager> manager;
    std::thread::id owner_thread;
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

gui_status_t checkOwner(const gui_theme_manager_t* handle) noexcept {
    if (!handle || !handle->manager) return GUI_STATUS_INVALID_ARGUMENT;
    if (std::this_thread::get_id() != handle->owner_thread) return GUI_STATUS_WRONG_THREAD;
    return GUI_STATUS_OK;
}

} // namespace

extern "C" {

GUI_C_API uint32_t GUI_C_CALL gui_c_abi_version(void) {
    return GUI_C_ABI_VERSION;
}

GUI_C_API const char* GUI_C_CALL gui_c_version_string(void) {
    static const std::string kVersion =
        std::to_string(GUI_VERSION_MAJOR) + "." +
        std::to_string(GUI_VERSION_MINOR) + "." +
        std::to_string(GUI_VERSION_PATCH);
    return kVersion.c_str();
}

GUI_C_API gui_status_t GUI_C_CALL gui_theme_manager_create(gui_theme_manager_t** out_handle) {
    if (!out_handle) return GUI_STATUS_INVALID_ARGUMENT;
    *out_handle = nullptr;
    try {
        auto mgr = graphics_ui::core::ThemeManager::create();
        if (!mgr) return mapError(mgr.error());
        auto* box = new (std::nothrow) gui_theme_manager_t{std::move(*mgr), std::this_thread::get_id()};
        if (!box) return GUI_STATUS_OUT_OF_MEMORY;
        *out_handle = box;
        return GUI_STATUS_OK;
    } catch (const std::bad_alloc&) {
        return GUI_STATUS_OUT_OF_MEMORY;
    } catch (...) {
        return GUI_STATUS_INTERNAL_ERROR;
    }
}

GUI_C_API void GUI_C_CALL gui_theme_manager_destroy(gui_theme_manager_t* handle) {
    if (!handle) return;
    if (std::this_thread::get_id() != handle->owner_thread) {
        // 소유 스레드가 아니면 객체를 파괴하지 않고 안전하게 반환한다(엄격 검사는 destroy_checked 사용).
        return;
    }
    delete handle;
}

GUI_C_API gui_status_t GUI_C_CALL gui_theme_manager_destroy_checked(gui_theme_manager_t* handle) {
    if (!handle) return GUI_STATUS_INVALID_ARGUMENT;
    if (std::this_thread::get_id() != handle->owner_thread) return GUI_STATUS_WRONG_THREAD;
    delete handle;
    return GUI_STATUS_OK;
}

GUI_C_API gui_status_t GUI_C_CALL gui_theme_manager_register_official_themes(
    gui_theme_manager_t* handle,
    size_t* out_count) {
    if (const auto st = checkOwner(handle); st != GUI_STATUS_OK) return st;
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

GUI_C_API gui_status_t GUI_C_CALL gui_theme_manager_set_theme(
    gui_theme_manager_t* handle,
    const char* theme_id) {
    if (const auto st = checkOwner(handle); st != GUI_STATUS_OK) return st;
    if (!theme_id || theme_id[0] == '\0') {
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

GUI_C_API gui_status_t GUI_C_CALL gui_theme_manager_active_theme_id(
    const gui_theme_manager_t* handle,
    char* out_buf,
    size_t buf_cap,
    size_t* out_len) {
    if (const auto st = checkOwner(handle); st != GUI_STATUS_OK) return st;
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

GUI_C_API gui_status_t GUI_C_CALL gui_theme_manager_export_active_aot(
    const gui_theme_manager_t* handle,
    uint8_t** out_bytes,
    size_t* out_size) {
    if (out_bytes) *out_bytes = nullptr;
    if (out_size) *out_size = 0;
    if (const auto st = checkOwner(handle); st != GUI_STATUS_OK) return st;
    if (!out_bytes || !out_size) return GUI_STATUS_INVALID_ARGUMENT;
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

GUI_C_API void GUI_C_CALL gui_c_bytes_free(uint8_t* ptr) {
    delete[] ptr;
}

} // extern "C"
