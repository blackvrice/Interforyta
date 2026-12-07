/* P34-03: 순수 C11 (.c) 독립 find_package GUI 소비자 예제다. */

#ifdef __cplusplus
#error "This consumer must be compiled with a pure C11 compiler, not C++."
#endif

#include <graphics-ui/c_api/graphics_ui_c.h>

#include <stdio.h>
#include <string.h>

_Static_assert(GUI_C_ABI_VERSION == 1u, "Expected GraphicsUI C ABI v1");

typedef struct app_state_t {
    int click_count;
    int toggle_count;
} app_state_t;

static void GUI_C_CALL on_action_click(const gui_event_t* ev, void* user_data) {
    app_state_t* st = (app_state_t*)user_data;
    if (!ev || !st) return;
    if (ev->element_id && strcmp(ev->element_id, "btnRun") == 0) {
        st->click_count += 1;
    } else if (ev->element_id && strcmp(ev->element_id, "chkPreview") == 0) {
        st->toggle_count += 1;
    }
}

int main(void) {
    gui_app_t* app = NULL;
    if (gui_app_create(&app) != GUI_STATUS_OK || !app) return 1;

    size_t theme_count = 0;
    if (gui_app_register_official_themes(app, &theme_count) != GUI_STATUS_OK || theme_count < 50) return 2;
    if (gui_app_set_theme(app, "fluent2.dark") != GUI_STATUS_OK) return 3;

    /* 1) 메인 창 + 컨트롤 트리 구성. */
    gui_window_t* win = NULL;
    if (gui_window_create(app, "Pure C11 Consumer App", 960.0, 600.0, 1.25, &win) != GUI_STATUS_OK || !win) {
        return 4;
    }

    gui_element_desc_t root_desc = {
        "root", NULL, GUI_CONTROL_PANEL, GUI_LAYOUT_FLOW_COLUMN, NULL, 960.0, 600.0, 16.0, 10.0, 1, 0
    };
    gui_element_desc_t btn_desc = {
        "btnRun", "root", GUI_CONTROL_BUTTON, GUI_LAYOUT_FLOW_COLUMN, "Run Task", 180.0, 38.0, 0.0, 0.0, 1, 0
    };
    gui_element_desc_t chk_desc = {
        "chkPreview", "root", GUI_CONTROL_CHECK_BOX, GUI_LAYOUT_FLOW_COLUMN, "Live Preview", 200.0, 28.0, 0.0, 0.0, 1, 0
    };
    gui_element_desc_t txt_desc = {
        "txtNote", "root", GUI_CONTROL_TEXT_BOX, GUI_LAYOUT_FLOW_COLUMN, "", 280.0, 32.0, 0.0, 0.0, 1, 0
    };
    gui_element_desc_t prg_desc = {
        "prgJob", "root", GUI_CONTROL_PROGRESS_BAR, GUI_LAYOUT_FLOW_COLUMN, "Job", 280.0, 22.0, 0.0, 0.0, 1, 0
    };

    if (gui_window_create_element(win, &root_desc) != GUI_STATUS_OK) return 5;
    if (gui_window_create_element(win, &btn_desc) != GUI_STATUS_OK) return 6;
    if (gui_window_create_element(win, &chk_desc) != GUI_STATUS_OK) return 7;
    if (gui_window_create_element(win, &txt_desc) != GUI_STATUS_OK) return 8;
    if (gui_window_create_element(win, &prg_desc) != GUI_STATUS_OK) return 9;
    if (gui_window_layout(win) != GUI_STATUS_OK) return 10;

    /* 2) 이벤트 콜백 등록 및 실제 포인터/텍스트 입력 수행. */
    app_state_t state = {0, 0};
    if (gui_window_on_event(win, "btnRun", GUI_EVENT_CLICK, on_action_click, &state) != GUI_STATUS_OK) return 11;
    if (gui_window_on_event(win, "chkPreview", GUI_EVENT_CLICK, on_action_click, &state) != GUI_STATUS_OK) return 12;

    gui_rect_t br = {0.0, 0.0, 0.0, 0.0};
    if (gui_window_element_bounds(win, "btnRun", &br) != GUI_STATUS_OK || br.width <= 0.0) return 13;
    const double bx = br.x + br.width * 0.5;
    const double by = br.y + br.height * 0.5;
    if (gui_window_dispatch_pointer_move(win, bx, by) != GUI_STATUS_OK) return 14;
    if (gui_window_dispatch_pointer_down(win, bx, by) != GUI_STATUS_OK) return 15;
    if (gui_window_dispatch_pointer_up(win, bx, by) != GUI_STATUS_OK) return 16;

    gui_rect_t cr = {0.0, 0.0, 0.0, 0.0};
    if (gui_window_element_bounds(win, "chkPreview", &cr) != GUI_STATUS_OK) return 17;
    const double cx = cr.x + cr.width * 0.5;
    const double cy = cr.y + cr.height * 0.5;
    if (gui_window_dispatch_pointer_move(win, cx, cy) != GUI_STATUS_OK) return 18;
    if (gui_window_dispatch_pointer_down(win, cx, cy) != GUI_STATUS_OK) return 19;
    if (gui_window_dispatch_pointer_up(win, cx, cy) != GUI_STATUS_OK) return 20;

    if (state.click_count != 1 || state.toggle_count != 1) return 21;

    if (gui_window_set_focus(win, "txtNote") != GUI_STATUS_OK) return 22;
    if (gui_window_dispatch_text_input(win, "Pure C11 Input") != GUI_STATUS_OK) return 23;
    if (gui_window_set_number_property(win, "prgJob", "progress", 0.9) != GUI_STATUS_OK) return 24;

    /* 3) GXML/GCSS 선언형 창 마운트 + 실시간 테마 전환. */
    gui_window_t* gxml_win = NULL;
    if (gui_window_create(app, "Pure C11 GXML Window", 640.0, 400.0, 1.0, &gxml_win) != GUI_STATUS_OK || !gxml_win) {
        return 25;
    }
    size_t mounted = 0;
    if (gui_window_mount_gxml(
            gxml_win,
            "<Panel id=\"gRoot\" width=\"640\" height=\"400\">"
            "<Button id=\"gOk\" label=\"OK\" width=\"120\" height=\"32\"/></Panel>",
            "Button { background: theme(accent); color: theme(text_primary); }",
            &mounted) != GUI_STATUS_OK || mounted < 2) {
        return 26;
    }

    if (gui_app_set_theme(app, "material3.light") != GUI_STATUS_OK) return 27;
    char theme_buf[64];
    size_t theme_len = 0;
    if (gui_app_active_theme_id(app, theme_buf, sizeof(theme_buf), &theme_len) != GUI_STATUS_OK ||
        strcmp(theme_buf, "material3.light") != 0) {
        return 28;
    }

    gui_render_summary_t main_sum = {0, 0, 0, 0};
    gui_render_summary_t gxml_sum = {0, 0, 0, 0};
    if (gui_window_render_frame(win, &main_sum) != GUI_STATUS_OK || main_sum.draw_command_count == 0) return 29;
    if (gui_window_render_frame(gxml_win, &gxml_sum) != GUI_STATUS_OK || gxml_sum.draw_command_count == 0) return 30;

    /* 4) 정상 종료. */
    if (gui_window_destroy_checked(gxml_win) != GUI_STATUS_OK) return 31;
    if (gui_window_destroy_checked(win) != GUI_STATUS_OK) return 32;
    if (gui_app_destroy_checked(app) != GUI_STATUS_OK) return 33;

    printf("C11_GUI_CONSUMER_PASS abi=%u themes=%zu main_cmds=%zu gxml_cmds=%zu active_theme=%s\n",
           gui_c_abi_version(), theme_count, main_sum.draw_command_count, gxml_sum.draw_command_count, theme_buf);
    return 0;
}
