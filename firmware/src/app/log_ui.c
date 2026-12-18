/* SET > QSO/RX Log: see log_ui.h */
#include "FreeRTOS.h"
#include "task.h"
#include "call_log.h"
#include "call_ui.h"
#include "log_ui.h"
#include "menu_ui.h"
#include "popup.h"
#include "theme.h"
#include "sd_paths.h"
#include "lang.h"

#define LBL_X     14
#define VAL_X     150
#define ROW_H     34
#define CLEAR_MS  3000                  /* CLEAR LOG's second press, within this */

static struct {
    lv_obj_t *root;
    lv_obj_t *count, *k_show[CALL_SHOW_N], *clear_text;
    void (*exit)(void), (*view)(void);
    uint32_t seq_shown;
    int show_shown;
    TickType_t clear_armed;             /* 0: CLEAR LOG not pressed once */
} g;

static void on_return(lv_event_t *e)
{
    (void)e;
    if (g.exit)
        g.exit();
}

static void on_show(lv_event_t *e)
{
    call_ui_set_show((int)(intptr_t)lv_event_get_user_data(e));
}

static void on_view(lv_event_t *e)
{
    (void)e;
    g.clear_armed = 0;
    if (g.view)
        g.view();
}

static void on_clear(lv_event_t *e)
{
    (void)e;
    if (!call_log_count()) {
        menu_ui_note(tr(STR_LOG_LOG_NOTHING_TO_CLEAR));
        return;
    }
    if (!g.clear_armed) {
        g.clear_armed = xTaskGetTickCount() | 1;
        return;
    }
    call_log_clear();                   /* the file follows a while after (call_log_poll) */
    g.clear_armed = 0;
}

static lv_obj_t *key(int x, int y, int w, int h, lv_event_cb_t cb, intptr_t id, const char *name)
{
    lv_obj_t *k = ui_box(g.root, x, y, w, h);

    ui_tile_style(k, UI_TILE_NORMAL);
    lv_obj_set_style_bg_color(k, ui_c(UI_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, (void *)id);
    if (name)
        lv_obj_center(ui_text(k, &ui_font_semi_14, UI_FG, name));
    return k;
}

static lv_obj_t *row(int y, const char *name, const char *value)
{
    lv_obj_t *l = ui_text(g.root, &ui_font_semi_14, UI_DIM, name);

    lv_obj_set_pos(l, LBL_X, y + 6);
    l = ui_text(g.root, &ui_font_bold_16, UI_FG, value);
    lv_obj_set_pos(l, VAL_X, y + 5);
    return l;
}

void log_ui_build(lv_obj_t *root, int top, void (*exit)(void), void (*view)(void))
{
    int y = top + 6, ky = LV_VER_RES - 23 - UI_POPUP_RETURN_H - 6;
    lv_obj_t *k;

    g.root = root;
    g.exit = exit;
    g.view = view;
    g.seq_shown = 0;
    g.show_shown = -1;
    g.clear_armed = 0;
    row(y, tr(STR_LOG_RX_HISTORY_LOG), tr(STR_LOG_ON_EVERY_DIGITAL_VOICE));
    y += ROW_H;
    g.count = row(y, tr(STR_LOG_ENTRIES), "");
    y += ROW_H;
    {
        char path[40];

        sdp_file_path(SDF_CALLLOG, path, sizeof path);  /* \SHACKBOX\CONFIG's, else \IC-705's */
        row(y, tr(STR_LOG_FILE), path);
    }
    y += ROW_H;
    lv_obj_set_pos(ui_text(root, &ui_font_semi_14, UI_DIM, tr(STR_LOG_CALL_DISPLAY)), LBL_X, y + 6);
    for (int i = 0; i < CALL_SHOW_N; i++)
        g.k_show[i] = key(VAL_X + i * 82, y, 78, 26, on_show, i, call_ui_show_name(i));
    y += ROW_H + 4;
    lv_obj_set_pos(ui_text(root, &ui_font_semi_12, UI_DIM,
                           tr(STR_LOG_THE_NEWEST_KEPT_NO)),
                   LBL_X, y);
    key(LBL_X, ky, 120, UI_POPUP_RETURN_H, on_view, 0, tr(STR_LOG_VIEW));
    k = key(LBL_X + 132, ky, 120, UI_POPUP_RETURN_H, on_clear, 0, 0);
    g.clear_text = ui_text(k, &ui_font_semi_14, UI_FG, tr(STR_LOG_CLEAR_LOG));
    lv_obj_center(g.clear_text);
    ui_return_icon(key(LV_HOR_RES - 10 - UI_POPUP_RETURN_W, ky, UI_POPUP_RETURN_W, UI_POPUP_RETURN_H,
                       on_return, 0, 0));
}

void log_ui_update(void)
{
    char t[32];
    int armed, show;

    if (!g.root)
        return;
    if (g.clear_armed && xTaskGetTickCount() - g.clear_armed > pdMS_TO_TICKS(CLEAR_MS))
        g.clear_armed = 0;
    armed = g.clear_armed != 0;
    lv_label_set_text(g.clear_text, armed ? tr(STR_LOG_SURE) : tr(STR_LOG_CLEAR_LOG));
    lv_obj_set_style_text_color(g.clear_text, ui_c(armed ? UI_RED : UI_FG), 0);
    show = call_ui_show();
    if (g.show_shown != show) {
        g.show_shown = show;
        for (int i = 0; i < CALL_SHOW_N; i++)
            lv_obj_set_style_bg_color(g.k_show[i], ui_c(i == show ? UI_SELECT : UI_UNSEL), 0);
    }
    if (g.seq_shown != call_log_seq()) {
        g.seq_shown = call_log_seq();
        lv_snprintf(t, sizeof t, tr(STR_LOG_OF), call_log_count(), CALL_LOG_N);
        lv_label_set_text(g.count, t);
    }
}

void log_ui_closed(void)
{
    g.root = 0;
}
