/* The MPAD page: see mpad_ui.h */
#include "FreeRTOS.h"
#include "task.h"
#include "memory.h"
#include "menu_ui.h"
#include "mpad.h"
#include "mpad_ui.h"
#include "popup.h"
#include "radio.h"
#include "theme.h"
#include "lang.h"

#define COLS      2
#define ROWS      (MPAD_N / COLS)
#define KEYS_X    (LV_HOR_RES - 70)
#define CLEAR_MS  3000                  /* CLEAR's second press, within this */

static struct {
    lv_obj_t *root;
    lv_obj_t *cell[MPAD_N], *num[MPAD_N], *freq[MPAD_N], *mode[MPAD_N];
    lv_obj_t *clear_text, *count_text;
    void (*exit)(void), (*done)(void);
    uint32_t seq_shown;                 /* mpad_seq() when drawn; 0 draw again */
    TickType_t clear_armed;             /* 0: CLEAR not pressed once */
} p;

/* "146.520.00", as the main screen shows a frequency */
static void freq_text(char *t, int size, uint32_t hz)
{
    lv_snprintf(t, size, "%lu.%03lu.%02lu", (unsigned long)(hz / 1000000),
                (unsigned long)(hz / 1000 % 1000), (unsigned long)(hz % 1000 / 10));
}

/* memo @i touched: the radio to it, receiving, as MEMORY's tune_to */
static void on_memo(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    struct mpad_memo m;
    char t[40];

    p.clear_armed = 0;
    if (!mpad_get(i, &m)) {
        menu_ui_note(tr(STR_MPAD_MPAD_EMPTY_WRITE_FILLS));
        return;
    }
    if (!radio_can_tune(m.hz) || !radio_mode_ok(m.mode, m.hz)) {
        lv_snprintf(t, sizeof t, tr(STR_MPAD_MPAD_CAN_T_TUNE), i + 1);
        menu_ui_note(t);
        return;
    }
    radio_request(m.hz, m.mode);
    if (p.done)
        p.done();
}

/* what the radio is on (or about to be), as MEMORY's WRITE */
static void on_write(lv_event_t *e)
{
    uint32_t hz = radio_want_hz ? radio_want_hz : radio.hz;
    int mode = radio_want_mode >= 0 ? radio_want_mode : radio.mode;

    (void)e;
    p.clear_armed = 0;
    if (!hz) {
        menu_ui_note(tr(STR_MPAD_WRITE_NO_FREQUENCY_YET));
        return;
    }
    menu_ui_note(mpad_write(hz, mode) ? tr(STR_MPAD_MPAD_WRITTEN) : tr(STR_MPAD_MPAD_THE_NEWEST_ALREADY));
}

static void on_clear(lv_event_t *e)
{
    (void)e;
    if (!mpad_count()) {
        menu_ui_note(tr(STR_MPAD_MPAD_NOTHING_TO_CLEAR));
        return;
    }
    if (!p.clear_armed) {
        p.clear_armed = xTaskGetTickCount() | 1;
        return;
    }
    mpad_clear();
    p.clear_armed = 0;
}

static void on_return(lv_event_t *e)
{
    (void)e;
    if (p.exit)
        p.exit();
}

static lv_obj_t *key(int y, int h, lv_event_cb_t cb)
{
    lv_obj_t *k = ui_box(p.root, KEYS_X, y, 64, h);

    ui_tile_style(k, UI_TILE_NORMAL);
    lv_obj_set_style_bg_color(k, ui_c(UI_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, 0);
    return k;
}

void mpad_ui_build(lv_obj_t *root, int top, void (*exit)(void), void (*done)(void))
{
    int h = LV_VER_RES - 23 - top, rh = (h - 22) / ROWS, cw = (KEYS_X - 8) / COLS;
    lv_obj_t *k;

    p.root = root;
    p.exit = exit;
    p.done = done;
    p.seq_shown = 0;
    p.clear_armed = 0;
    for (int i = 0; i < MPAD_N; i++) {
        lv_obj_t *b = ui_box(root, 2 + i / ROWS * cw, top + 2 + i % ROWS * rh, cw - 4, rh - 4);

        ui_tile_style(b, UI_TILE_NORMAL);
        lv_obj_set_style_bg_color(b, ui_c(UI_PRESSED), LV_STATE_PRESSED);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(b, on_memo, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        p.cell[i] = b;
        p.num[i] = ui_text(b, &ui_font_semi_14, UI_DIM, "");
        lv_obj_align(p.num[i], LV_ALIGN_LEFT_MID, 6, 0);
        p.freq[i] = ui_text(b, &ui_font_bold_18, UI_FG, "");
        lv_obj_align(p.freq[i], LV_ALIGN_LEFT_MID, 26, 0);
        p.mode[i] = ui_text(b, &ui_font_bold_16, UI_GREEN, "");
        lv_obj_align(p.mode[i], LV_ALIGN_RIGHT_MID, -8, 0);
    }
    p.count_text = ui_text(root, &ui_font_semi_12, UI_DIM, "");
    lv_obj_align(p.count_text, LV_ALIGN_TOP_LEFT, 8, top + ROWS * rh + 4);

    k = key(top + 4, 44, on_write);
    lv_obj_center(ui_text(k, &ui_font_bold_16, UI_FG, tr(STR_MPAD_WRITE)));
    k = key(top + 56, 44, on_clear);
    p.clear_text = ui_text(k, &ui_font_bold_16, UI_FG, tr(STR_MPAD_CLEAR));
    lv_obj_center(p.clear_text);
    ui_return_icon(key(h - UI_POPUP_RETURN_H - 6 + top, UI_POPUP_RETURN_H, on_return));
}

void mpad_ui_update(void)
{
    char t[40];
    int armed, n;

    if (!p.root)
        return;
    if (p.clear_armed && xTaskGetTickCount() - p.clear_armed > pdMS_TO_TICKS(CLEAR_MS))
        p.clear_armed = 0;
    armed = p.clear_armed != 0;
    lv_label_set_text(p.clear_text, armed ? tr(STR_MPAD_SURE) : tr(STR_MPAD_CLEAR));
    lv_obj_set_style_text_color(p.clear_text, ui_c(armed ? UI_RED : UI_FG), 0);
    if (p.seq_shown == mpad_seq())
        return;
    p.seq_shown = mpad_seq();
    n = mpad_count();
    for (int i = 0; i < MPAD_N; i++) {
        struct mpad_memo m;
        int used = mpad_get(i, &m);

        lv_snprintf(t, sizeof t, "%d", i + 1);
        lv_label_set_text(p.num[i], t);
        if (used) {
            freq_text(t, sizeof t, m.hz);
            lv_label_set_text(p.freq[i], t);
            lv_label_set_text(p.mode[i], memory_mode_name(m.mode));
        } else {
            lv_label_set_text(p.freq[i], "-");
            lv_label_set_text(p.mode[i], "");
        }
        lv_obj_set_style_text_color(p.freq[i], ui_c(used ? UI_FG : UI_FAINT), 0);
        ui_tile_style(p.cell[i], used ? UI_TILE_NORMAL : UI_TILE_OFF);
    }
    lv_snprintf(t, sizeof t, tr(STR_MPAD_OF_NEWEST_FIRST_A), n, MPAD_N);
    lv_label_set_text(p.count_text, t);
}

void mpad_ui_closed(void)
{
    p.root = 0;
}
