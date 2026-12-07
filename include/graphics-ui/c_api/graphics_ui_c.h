#ifndef GRAPHICS_UI_C_API_H
#define GRAPHICS_UI_C_API_H

#include <stddef.h>
#include <stdint.h>

/* Symbol export macro for static and shared (DLL/SO/DYLIB) builds. */
#if defined(GUI_C_API_SHARED)
#  if defined(_WIN32) || defined(__CYGWIN__)
#    if defined(GUI_C_API_EXPORTS)
#      define GUI_C_API __declspec(dllexport)
#    else
#      define GUI_C_API __declspec(dllimport)
#    endif
#  elif defined(__GNUC__) || defined(__clang__)
#    define GUI_C_API __attribute__((visibility("default")))
#  else
#    define GUI_C_API
#  endif
#else
#  define GUI_C_API
#endif

/* Explicit C ABI calling convention. */
#if defined(_WIN32)
#  define GUI_C_CALL __cdecl
#else
#  define GUI_C_CALL
#endif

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
GUI_C_API uint32_t GUI_C_CALL gui_c_abi_version(void);
GUI_C_API const char* GUI_C_CALL gui_c_version_string(void);

/* ThemeManager lifecycle (owner-thread bound, caller owns handle). */
GUI_C_API gui_status_t GUI_C_CALL gui_theme_manager_create(gui_theme_manager_t** out_handle);
GUI_C_API void GUI_C_CALL gui_theme_manager_destroy(gui_theme_manager_t* handle);
GUI_C_API gui_status_t GUI_C_CALL gui_theme_manager_destroy_checked(gui_theme_manager_t* handle);

/* Register official built-in themes and query/switch active theme. */
GUI_C_API gui_status_t GUI_C_CALL gui_theme_manager_register_official_themes(
    gui_theme_manager_t* handle,
    size_t* out_count);
GUI_C_API gui_status_t GUI_C_CALL gui_theme_manager_set_theme(
    gui_theme_manager_t* handle,
    const char* theme_id);
GUI_C_API gui_status_t GUI_C_CALL gui_theme_manager_active_theme_id(
    const gui_theme_manager_t* handle,
    char* out_buf,
    size_t buf_cap,
    size_t* out_len);

/* Compile active theme into binary AOT (.guit) bytes; free via gui_c_bytes_free. */
GUI_C_API gui_status_t GUI_C_CALL gui_theme_manager_export_active_aot(
    const gui_theme_manager_t* handle,
    uint8_t** out_bytes,
    size_t* out_size);
GUI_C_API void GUI_C_CALL gui_c_bytes_free(uint8_t* ptr);

#ifdef __cplusplus
}
#endif

#endif /* GRAPHICS_UI_C_API_H */
