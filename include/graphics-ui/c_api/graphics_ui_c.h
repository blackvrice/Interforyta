#ifndef GRAPHICS_UI_C_API_H
#define GRAPHICS_UI_C_API_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GUI_C_ABI_VERSION 1u

typedef enum gui_status_t {
    GUI_STATUS_OK = 0,
    GUI_STATUS_INVALID_ARGUMENT = 1,
    GUI_STATUS_NOT_FOUND = 2,
    GUI_STATUS_BUFFER_TOO_SMALL = 3,
    GUI_STATUS_WRONG_THREAD = 4,
    GUI_STATUS_OUT_OF_MEMORY = 5,
    GUI_STATUS_INTERNAL_ERROR = 6
} gui_status_t;

typedef struct gui_theme_manager_t gui_theme_manager_t;

/* Version and ABI identity. */
uint32_t gui_c_abi_version(void);
const char* gui_c_version_string(void);

/* ThemeManager lifecycle (owner-thread bound, caller owns handle). */
gui_status_t gui_theme_manager_create(gui_theme_manager_t** out_handle);
void gui_theme_manager_destroy(gui_theme_manager_t* handle);

/* Register official built-in themes and query/switch active theme. */
gui_status_t gui_theme_manager_register_official_themes(gui_theme_manager_t* handle, size_t* out_count);
gui_status_t gui_theme_manager_set_theme(gui_theme_manager_t* handle, const char* theme_id);
gui_status_t gui_theme_manager_active_theme_id(
    const gui_theme_manager_t* handle,
    char* out_buf,
    size_t buf_cap,
    size_t* out_len);

/* Compile active theme into binary AOT (.guit) bytes; free via gui_c_bytes_free. */
gui_status_t gui_theme_manager_export_active_aot(
    const gui_theme_manager_t* handle,
    uint8_t** out_bytes,
    size_t* out_size);
void gui_c_bytes_free(uint8_t* ptr);

#ifdef __cplusplus
}
#endif

#endif /* GRAPHICS_UI_C_API_H */
