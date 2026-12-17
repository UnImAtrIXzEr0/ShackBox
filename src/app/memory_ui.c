/* The MEMORY page: see memory_ui.h */
#include "FreeRTOS.h"
#include "task.h"
#include "memory.h"
#include "memory_ui.h"
#include "menu_ui.h"
#include "popup.h"
#include "radio.h"
#include "theme.h"
#include "lang.h"

#define ROWS      6
#define KEYS_X    (LV_HOR_RES - 70)
#define CLEAR_MS  3000                  /* CLEAR's second press, within this */

static struct {
    lv_obj_t *root;
    lv_obj_t *row[ROWS], *num[ROWS], *freq[ROWS], *mode[ROWS], *name[ROWS];
    lv_obj_t *clear_key, *clear_text, *page_text;
    void (*exit)(void), (*done)(void);
    int top;                            /* the first channel shown */
    uint32_t seq_shown;                 /* memory_seq() when drawn; 0 draw again */
    int sel_shown;
    TickType_t clear_armed;             /* 0: CLEAR not pressed once */
} m;

static int sel;                         /* the channel picked, kept from one opening to the next */

/* "146.520.00", as the main screen shows a frequency */
static void freq_text(char *t, int size, uint32_t hz)
{
    lv_snprintf(t, size, "%lu.%03lu.%02lu", (unsigned long)(hz / 1000000),
                (unsigned long)(hz / 1000 % 1000), (unsigned long)(hz % 1000 / 10));
}

static void pick(int ch)
{
    if (ch < 0)
        ch = 0;
    if (ch > MEM_N - 1)
        ch = MEM_N - 1;
    sel = ch;
    m.top = sel / ROWS * ROWS;          /* a page of six at a time */
    m.clear_armed = 0;
}

static void tune_to(int ch)
{
    struct mem_ch c;
    char t[40];

    if (!memory_get(ch, &c)) {
        lv_snprintf(t, sizeof t, tr(STR_MEM_MEMORY_EMPTY), ch + 1);
        menu_ui_note(t);
        return;
    }
    if (!radio_can_tune(c.hz) || !radio_mode_ok(c.mode, c.hz)) {
        lv_snprintf(t, sizeof t, tr(STR_MEM_MEMORY_CAN_T_TUNE), ch + 1);
        menu_ui_note(t);
        return;
    }
    radio_request(c.hz, c.mode);
    if (m.done)
        m.done();
}

static void on_row(lv_event_t *e)
{
    int ch = m.top + (int)(intptr_t)lv_event_get_user_data(e);

    if (ch == sel)
        tune_to(ch);                    /* a second touch */
    else
        pick(ch);
}

static void on_up(lv_event_t *e)
{
    (void)e;
    pick(sel - ROWS);
}

static void on_down(lv_event_t *e)
{
    (void)e;
    pick(sel + ROWS);
}

/* what the radio is on (or about to be), as radio_ui.c's tuned() */
static void on_write(lv_event_t *e)
{
    struct mem_ch c;
    uint32_t hz = radio_want_hz ? radio_want_hz : radio.hz;
    int mode = radio_want_mode >= 0 ? radio_want_mode : radio.mode;
    char t[40];

    (void)e;
    if (!hz) {
        menu_ui_note(tr(STR_MEM_WRITE_NO_FREQUENCY_YET));
        return;
    }
    if (!memory_get(sel, &c))
        c.name[0] = 0;                  /* a new channel: no name yet */
    c.hz = hz;
    c.mode = (int8_t)mode;
    memory_put(sel, &c);
    m.clear_armed = 0;
    lv_snprintf(t, sizeof t, tr(STR_MEM_MEMORY_WRITTEN), sel + 1);
    menu_ui_note(t);
}

static void on_clear(lv_event_t *e)
{
    struct mem_ch c;

    (void)e;
    if (!memory_get(sel, &c)) {
        menu_ui_note(tr(STR_MEM_CLEAR_THE_CHANNEL_IS));
        return;
    }
    if (!m.clear_armed) {
        m.clear_armed = xTaskGetTickCount() | 1;
        return;
    }
    memory_put(sel, 0);
    m.clear_armed = 0;
}

static void on_return(lv_event_t *e)
{
    (void)e;
    if (m.exit)
        m.exit();
}

static lv_obj_t *key(int y, int h, lv_event_cb_t cb)
{
    lv_obj_t *k = ui_box(m.root, KEYS_X, y, 64, h);

    ui_tile_style(k, UI_TILE_NORMAL);
    lv_obj_set_style_bg_color(k, ui_c(0x34445C), LV_STATE_PRESSED);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, 0);
    return k;
}

void memory_ui_build(lv_obj_t *root, int top, void (*exit)(void), void (*done)(void))
{
    int h = LV_VER_RES - 23 - top, rh = (h - 18) / ROWS, w = KEYS_X - 6;
    lv_obj_t *k;

    m.root = root;
    m.exit = exit;
    m.done = done;
    m.seq_shown = 0;
    m.clear_armed = 0;
    pick(sel);
    for (int r = 0; r < ROWS; r++) {
        lv_obj_t *b = ui_box(root, 0, top + r * rh, w, rh);

        lv_obj_set_style_border_side(b, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_border_color(b, ui_c(UI_EDGE), 0);
        lv_obj_set_style_bg_color(b, ui_c(0x0E6A80), 0);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(b, on_row, LV_EVENT_CLICKED, (void *)(intptr_t)r);
        m.row[r] = b;
        m.num[r] = ui_text(b, &ui_font_semi_14, UI_DIM, "");
        lv_obj_align(m.num[r], LV_ALIGN_LEFT_MID, 8, 0);
        m.freq[r] = ui_text(b, &ui_font_bold_18, UI_FG, "");
        lv_obj_align(m.freq[r], LV_ALIGN_LEFT_MID, 46, 0);
        m.mode[r] = ui_text(b, &ui_font_bold_16, UI_GREEN, "");
        lv_obj_align(m.mode[r], LV_ALIGN_LEFT_MID, 160, 0);
        m.name[r] = ui_text(b, &ui_font_bold_16, UI_CYAN, "");
        lv_obj_align(m.name[r], LV_ALIGN_LEFT_MID, 226, 0);
    }
    m.page_text = ui_text(root, &ui_font_semi_12, UI_DIM, "");
    lv_obj_align(m.page_text, LV_ALIGN_TOP_LEFT, 8, top + ROWS * rh + 2);

    k = key(top + 2, 38, on_up);
    lv_obj_center(ui_text(k, &ui_font_bold_18, UI_FG, "\xE2\x96\xB2"));
    k = key(top + 44, 38, on_down);
    lv_obj_center(ui_text(k, &ui_font_bold_18, UI_FG, "\xE2\x96\xBC"));
    k = key(top + 86, 38, on_write);
    lv_obj_center(ui_text(k, &ui_font_bold_16, UI_FG, tr(STR_MEM_WRITE)));
    m.clear_key = key(top + 128, 38, on_clear);
    m.clear_text = ui_text(m.clear_key, &ui_font_bold_16, UI_FG, tr(STR_MEM_CLEAR));
    lv_obj_center(m.clear_text);
    k = key(top + 172, UI_POPUP_RETURN_H, on_return);
    ui_return_icon(k);
}

void memory_ui_update(void)
{
    char t[24];
    int armed;

    if (!m.root)
        return;
    if (m.clear_armed && xTaskGetTickCount() - m.clear_armed > pdMS_TO_TICKS(CLEAR_MS))
        m.clear_armed = 0;
    armed = m.clear_armed != 0;
    lv_label_set_text(m.clear_text, armed ? tr(STR_MEM_SURE) : tr(STR_MEM_CLEAR));
    lv_obj_set_style_text_color(m.clear_text, ui_c(armed ? UI_RED : UI_FG), 0);
    if (m.seq_shown == memory_seq() && m.sel_shown == sel)
        return;
    m.seq_shown = memory_seq();
    m.sel_shown = sel;
    for (int r = 0; r < ROWS; r++) {
        int ch = m.top + r;
        struct mem_ch c;
        int used = ch < MEM_N && memory_get(ch, &c);

        if (ch < MEM_N) {
            lv_snprintf(t, sizeof t, "%03d", ch + 1);
            lv_label_set_text(m.num[r], t);
        } else {
            lv_label_set_text(m.num[r], "");
        }
        if (used) {
            freq_text(t, sizeof t, c.hz);
            lv_label_set_text(m.freq[r], t);
            lv_label_set_text(m.mode[r], memory_mode_name(c.mode));
            lv_label_set_text(m.name[r], c.name);
        } else {
            lv_label_set_text(m.freq[r], ch < MEM_N ? "-" : "");
            lv_label_set_text(m.mode[r], "");
            lv_label_set_text(m.name[r], "");
        }
        lv_obj_set_style_text_color(m.freq[r], ui_c(used ? UI_FG : UI_FAINT), 0);
        lv_obj_set_style_bg_opa(m.row[r], ch == sel ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
    lv_snprintf(t, sizeof t, tr(STR_MEM_OF), m.top + 1,
                m.top + ROWS < MEM_N ? m.top + ROWS : MEM_N, MEM_N);
    lv_label_set_text(m.page_text, t);
}

void memory_ui_closed(void)
{
    m.root = 0;
}

void memory_ui_dial(int steps)
{
    pick(sel + steps);
}

void memory_ui_push(void)
{
    tune_to(sel);
}
