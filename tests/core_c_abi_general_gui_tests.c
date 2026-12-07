/* P34-02: 순수 C11(.c) 범용 GUI C API 계약 테스트다 (C++/STL 문법 0). */

#include <graphics-ui/c_api/graphics_ui_c.h>

#include <stdio.h>
#include <string.h>

static int g_failures = 0;

static void expect_true(int cond, const char* msg) {
    if (!cond) {
        fprintf(stderr, "[FAIL] %s\n", msg);
        ++g_failures;
    }
}

typedef struct click_counter_t {
    int count;
    char last_id[64];
} click_counter_t;

static void GUI_C_CALL on_button_click(const gui_event_t* ev, void* user_data) {
    click_counter_t* cc = (click_counter_t*)user_data;
    if (!ev || !cc) return;
    cc->count += 1;
    if (ev->element_id) {
        size_t n = strlen(ev->element_id);
        if (n >= sizeof(cc->last_id)) n = sizeof(cc->last_id) - 1;
        memcpy(cc->last_id, ev->element_id, n);
        cc->last_id[n] = '\0';
    }
}

int main(void) {
    /* 1) Application + Theme 등록/전환. */
    gui_app_t* app = NULL;
    expect_true(gui_app_create(&app) == GUI_STATUS_OK && app != NULL, "gui_app_create");

    size_t theme_count = 0;
    expect_true(gui_app_register_official_themes(app, &theme_count) == GUI_STATUS_OK && theme_count >= 50,
                "gui_app_register_official_themes >= 50");
    expect_true(gui_app_set_theme(app, "fluent2.dark") == GUI_STATUS_OK, "gui_app_set_theme(fluent2.dark)");

    char theme_buf[64];
    size_t theme_len = 0;
    expect_true(gui_app_active_theme_id(app, theme_buf, sizeof(theme_buf), &theme_len) == GUI_STATUS_OK &&
                    strcmp(theme_buf, "fluent2.dark") == 0,
                "gui_app_active_theme_id == fluent2.dark");

    /* 2) Window 생성 + 컨트롤 트리 구성. */
    gui_window_t* win = NULL;
    expect_true(gui_window_create(app, "Pure C11 GUI Window", 960.0, 600.0, 1.25, &win) == GUI_STATUS_OK &&
                    win != NULL,
                "gui_window_create");

    gui_element_desc_t root_desc = {
        "cRoot", NULL, GUI_CONTROL_PANEL, GUI_LAYOUT_FLOW_COLUMN, NULL, 960.0, 600.0, 16.0, 8.0, 1, 0
    };
    gui_element_desc_t btn_desc = {
        "cBtn", "cRoot", GUI_CONTROL_BUTTON, GUI_LAYOUT_FLOW_COLUMN, "Apply", 160.0, 36.0, 0.0, 0.0, 1, 0
    };
    gui_element_desc_t chk_desc = {
        "cChk", "cRoot", GUI_CONTROL_CHECK_BOX, GUI_LAYOUT_FLOW_COLUMN, "Enable", 180.0, 28.0, 0.0, 0.0, 1, 0
    };
    gui_element_desc_t txt_desc = {
        "cTxt", "cRoot", GUI_CONTROL_TEXT_BOX, GUI_LAYOUT_FLOW_COLUMN, "", 240.0, 32.0, 0.0, 0.0, 1, 0
    };
    gui_element_desc_t prg_desc = {
        "cPrg", "cRoot", GUI_CONTROL_PROGRESS_BAR, GUI_LAYOUT_FLOW_COLUMN, "Progress", 240.0, 20.0, 0.0, 0.0, 1, 0
    };

    expect_true(gui_window_create_element(win, &root_desc) == GUI_STATUS_OK, "create cRoot");
    expect_true(gui_window_create_element(win, &btn_desc) == GUI_STATUS_OK, "create cBtn");
    expect_true(gui_window_create_element(win, &chk_desc) == GUI_STATUS_OK, "create cChk");
    expect_true(gui_window_create_element(win, &txt_desc) == GUI_STATUS_OK, "create cTxt");
    expect_true(gui_window_create_element(win, &prg_desc) == GUI_STATUS_OK, "create cPrg");

    size_t elem_cnt = 0;
    expect_true(gui_window_element_count(win, &elem_cnt) == GUI_STATUS_OK && elem_cnt == 5, "element_count == 5");
    expect_true(gui_window_layout(win) == GUI_STATUS_OK, "gui_window_layout");

    /* 3) 이벤트 등록 + 포인터 Hover/Click + 텍스트 입력 + 속성 설정. */
    click_counter_t counter = {0, {0}};
    expect_true(gui_window_on_event(win, "cBtn", GUI_EVENT_CLICK, on_button_click, &counter) == GUI_STATUS_OK,
                "gui_window_on_event");

    gui_rect_t btn_rect = {0.0, 0.0, 0.0, 0.0};
    expect_true(gui_window_element_bounds(win, "cBtn", &btn_rect) == GUI_STATUS_OK && btn_rect.width > 0.0,
                "gui_window_element_bounds(cBtn)");

    const double bx = btn_rect.x + btn_rect.width * 0.5;
    const double by = btn_rect.y + btn_rect.height * 0.5;
    expect_true(gui_window_dispatch_pointer_move(win, bx, by) == GUI_STATUS_OK, "pointer_move");

    gui_visual_state_t st = GUI_STATE_NORMAL;
    expect_true(gui_window_visual_state(win, "cBtn", &st) == GUI_STATUS_OK && st == GUI_STATE_HOVER,
                "visual_state == HOVER");

    expect_true(gui_window_dispatch_pointer_down(win, bx, by) == GUI_STATUS_OK, "pointer_down");
    expect_true(gui_window_dispatch_pointer_up(win, bx, by) == GUI_STATUS_OK, "pointer_up");
    expect_true(counter.count == 1 && strcmp(counter.last_id, "cBtn") == 0, "C11 click callback invoked");

    expect_true(gui_window_set_focus(win, "cTxt") == GUI_STATUS_OK, "set_focus(cTxt)");
    expect_true(gui_window_dispatch_text_input(win, "Hello C11") == GUI_STATUS_OK, "dispatch_text_input");
    expect_true(gui_window_set_text(win, "cBtn", "Applied") == GUI_STATUS_OK, "set_text(cBtn)");

    char text_buf[64];
    size_t text_len = 0;
    expect_true(gui_window_get_text(win, "cBtn", text_buf, sizeof(text_buf), &text_len) == GUI_STATUS_OK &&
                    strcmp(text_buf, "Applied") == 0,
                "get_text(cBtn) == Applied");
    expect_true(gui_window_set_number_property(win, "cPrg", "progress", 0.8) == GUI_STATUS_OK,
                "set_number_property(progress)");

    /* 4) Dialog/Modal Overlay + Render 요약 검증. */
    gui_rect_t dlg_anchor = {200.0, 120.0, 320.0, 180.0};
    const char* dlg_items[2] = {"OK", "Cancel"};
    expect_true(gui_window_open_dialog_overlay(win, "cModalDlg", &dlg_anchor, 1, dlg_items, 2) == GUI_STATUS_OK,
                "open_dialog_overlay");

    gui_render_summary_t summary = {0, 0, 0, 0};
    expect_true(gui_window_render_frame(win, &summary) == GUI_STATUS_OK &&
                    summary.draw_command_count > 0 && summary.semantic_node_count >= 5 &&
                    summary.active_overlay_count == 1,
                "render_frame with active modal overlay");

    int32_t closed = 0;
    expect_true(gui_window_close_top_overlay(win, &closed) == GUI_STATUS_OK && closed == 1, "close_top_overlay");

    /* 5) 두 번째 창에서 GXML/GCSS 선언형 마운트 + 실시간 테마 전환. */
    gui_window_t* gxml_win = NULL;
    expect_true(gui_window_create(app, "C11 GXML Window", 640.0, 400.0, 1.0, &gxml_win) == GUI_STATUS_OK &&
                    gxml_win != NULL,
                "gui_window_create(gxml_win)");
    size_t mounted = 0;
    expect_true(gui_window_mount_gxml(
                    gxml_win,
                    "<Panel id=\"gRoot\" width=\"640\" height=\"400\">"
                    "<Button id=\"gBtn\" label=\"GXML OK\" width=\"140\" height=\"34\"/></Panel>",
                    "Button { background: theme(accent); color: theme(text_primary); }",
                    &mounted) == GUI_STATUS_OK &&
                    mounted >= 2,
                "gui_window_mount_gxml >= 2");
    expect_true(gui_app_set_theme(app, "material3.light") == GUI_STATUS_OK, "switch theme to material3.light");

    gui_render_summary_t gsum = {0, 0, 0, 0};
    expect_true(gui_window_render_frame(gxml_win, &gsum) == GUI_STATUS_OK && gsum.draw_command_count > 0,
                "render_frame(gxml_win)");

    /* 6) 정상 정리. */
    expect_true(gui_window_destroy_checked(gxml_win) == GUI_STATUS_OK, "destroy gxml_win");
    expect_true(gui_window_destroy_checked(win) == GUI_STATUS_OK, "destroy win");
    expect_true(gui_app_destroy_checked(app) == GUI_STATUS_OK, "destroy app");

    if (g_failures == 0) {
        printf("core_c_abi_general_gui_contracts PASS (pure_c11=true, cmds=%zu, gxml_cmds=%zu, themes=%zu)\n",
               summary.draw_command_count, gsum.draw_command_count, theme_count);
        return 0;
    }
    fprintf(stderr, "core_c_abi_general_gui_contracts FAILED (%d failures)\n", g_failures);
    return 1;
}
