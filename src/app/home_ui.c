/* The HOME page: see home_ui.h */
#include <stdint.h>
#include "heap_room.h"
#include "home.h"
#include "home_ui.h"
#include "lib.h"
#include "menu_ui.h"
#include "popup.h"
#include "theme.h"
#include "sd_paths.h"

#define LEFT_W  380                     /* the text's width, left of the keys */
#define COLS    4
#define CELL_W  92
#define CELL_DX 96
#define CELL_H  18
#define CELL_DY 20
#define GRID_Y  62                      /* under @top */
#define HIST_Y  (GRID_Y + (HOME_N / COLS) * CELL_DY + 2)
#define HIST_DY 14
#define WARN_Y  (HIST_Y + 3 * HIST_DY + 2)
#define SIDE_X  390
#define KEY_W   82
#define KEY_H   40

static struct {
    lv_obj_t *root;
    void (*exit)(void);
    lv_obj_t *state, *heard, *last, *cell[HOME_N], *name[HOME_N], *hist[3], *on_key, *on_text;
    int sel, sel_shown, on_shown, codes_shown, card_shown;
    uint32_t seq_shown, locked_shown;
    char state_text[48];
} h;

static void on_return(lv_event_t *e)
{
    (void)e;
    if (h.exit)
        h.exit();
}

static void on_cell(lv_event_t *e)
{
    h.sel = (int)(intptr_t)lv_event_get_user_data(e);
}

static void on_on(lv_event_t *e)
{
    struct home_status s;

    (void)e;
    home_get(&s);
    home_set_on(!s.on);
}

static void on_test(lv_event_t *e)
{
    struct home_status s;
    char name[HOME_NAME_MAX + 1];

    (void)e;
    home_get(&s);
    if (!home_name(h.sel, name))
        menu_ui_note("TEST: no code picked");
    else if (s.busy)
        menu_ui_note("TEST: still sending");
    else
        home_test(h.sel);
}

static void on_reload(lv_event_t *e)
{
    (void)e;
    home_reload();
    h.codes_shown = -1;
}

static lv_obj_t *key(lv_obj_t *parent, int x, int y, int w, int hgt, lv_event_cb_t cb, intptr_t id, const char *name)
{
    lv_obj_t *k = ui_box(parent, x, y, w, hgt);

    ui_tile_style(k, UI_TILE_NORMAL);
    lv_obj_set_style_bg_color(k, ui_c(0x34445C), LV_STATE_PRESSED);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, (void *)id);
    if (name)
        lv_obj_center(ui_text(k, &ui_font_bold_16, UI_FG, name));
    return k;
}

static lv_obj_t *line(lv_obj_t *root, int y, const lv_font_t *font, uint32_t colour)
{
    lv_obj_t *l = ui_text(root, font, colour, "");

    lv_obj_set_pos(l, 8, y);
    lv_obj_set_width(l, LEFT_W);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    return l;
}

void home_ui_build(lv_obj_t *root, int top, void (*exit)(void))
{
    lv_obj_t *l;

    home_open();
    h.root = root;
    h.exit = exit;
    h.sel_shown = h.on_shown = h.codes_shown = h.card_shown = -1;
    h.seq_shown = 0;
    h.locked_shown = 0xFFFFFFFFu;
    h.state_text[0] = 0;
    h.state = line(root, top + 4, &ui_font_bold_16, UI_FG);
    h.heard = line(root, top + 24, &ui_font_semi_14, UI_FG);
    h.last = line(root, top + 42, &ui_font_semi_14, UI_CYAN);
    for (int i = 0; i < HOME_N; i++) {
        lv_obj_t *b = ui_box(root, 4 + i % COLS * CELL_DX, top + GRID_Y + i / COLS * CELL_DY, CELL_W, CELL_H);

        ui_tile_style(b, UI_TILE_NORMAL);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(b, on_cell, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        h.cell[i] = b;
        h.name[i] = ui_text(b, &ui_font_semi_12, UI_FG, "");
        lv_obj_set_width(h.name[i], CELL_W - 8);
        lv_label_set_long_mode(h.name[i], LV_LABEL_LONG_CLIP);
        lv_obj_align(h.name[i], LV_ALIGN_LEFT_MID, 4, 0);
    }
    for (int i = 0; i < 3; i++)
        h.hist[i] = line(root, top + HIST_Y + i * HIST_DY, &ui_font_semi_12, UI_DIM);
    l = ui_text(root, &ui_font_semi_12, UI_AMBER,
                "DTMF goes out in the clear: anyone listening can copy and replay it.\n"
                "Not for locks, garage doors, alarms or anything that must be safe.");
    lv_obj_set_pos(l, 8, top + WARN_Y);
    lv_obj_set_width(l, 372);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    h.on_key = key(root, SIDE_X, top + 4, KEY_W, KEY_H, on_on, 0, 0);
    h.on_text = ui_text(h.on_key, &ui_font_bold_16, UI_FG, "");
    lv_obj_center(h.on_text);
    key(root, SIDE_X, top + 50, KEY_W, KEY_H, on_test, 0, "TEST");
    key(root, SIDE_X, top + 96, KEY_W, KEY_H, on_reload, 0, "RELOAD");
    ui_return_icon(key(root, LV_HOR_RES - 10 - UI_POPUP_RETURN_W, LV_VER_RES - 23 - UI_POPUP_RETURN_H - 6,
                       UI_POPUP_RETURN_W, UI_POPUP_RETURN_H, on_return, 0, 0));
    home_ui_update();
}

static void set_text(lv_obj_t *o, const char *t, uint32_t colour)
{
    if (strcmp(lv_label_get_text(o), t))
        lv_label_set_text(o, t);
    lv_obj_set_style_text_color(o, ui_c(colour), 0);
}

/* the state line */
static void show_state(const struct home_status *s)
{
    char t[48];
    uint32_t colour = UI_DIM;

    if (!s->open || (!s->on && s->no_mem)) {
        format(t, sizeof t, "%s", HEAP_NO_ROOM);
        colour = UI_RED;
    } else if (!s->on) {
        format(t, sizeof t, "OFF");
    } else if (s->locked_s) {
        format(t, sizeof t, "ON: LOCKED, %lu:%02lu to go", (unsigned long)(s->locked_s / 60),
               (unsigned long)(s->locked_s % 60));
        colour = UI_RED;
    } else if (s->off_freq) {
        format(t, sizeof t, "ON: not on %lu.%03lu MHz", (unsigned long)(s->freq_hz / 1000000),
               (unsigned long)(s->freq_hz / 1000 % 1000));
        colour = UI_AMBER;
    } else {
        format(t, sizeof t, "ON: listening for *PIN CODE #");
        colour = UI_GREEN;
    }
    set_text(h.state, t, colour);
}

/* the third line: what is wrong with HOME.CSV, else the last action */
static void show_last(const struct home_status *s)
{
    char t[HOME_TEXT + 8];
    uint32_t colour = UI_AMBER;

    if (s->card == HOME_CARD_WAIT)
        format(t, sizeof t, "Reading " SDP_IN_OLD(HOME_FILE) " ...");
    else if (s->card == HOME_CARD_MISSING)
        format(t, sizeof t, "No " SDP_IN_OLD(HOME_FILE) " on the card (docs/HOME_AUTOMATION.md)");
    else if (s->card == HOME_CARD_ERROR)
        format(t, sizeof t, "HOME.CSV not read: no card, or over %d bytes", HOME_FILE_MAX);
    else if (!s->have_pin)
        format(t, sizeof t, "No #pin in HOME.CSV: every code is refused");
    else if (s->last[0])
        format(t, sizeof t, "Last: %s", s->last), colour = UI_CYAN;
    else if (s->bad)
        format(t, sizeof t, "HOME.CSV: %d lines skipped, the first line %d", s->bad, s->first_bad);
    else
        format(t, sizeof t, "Last: nothing yet"), colour = UI_DIM;
    set_text(h.last, t, colour);
}

void home_ui_update(void)
{
    struct home_status s;
    char t[64];

    if (!h.root)
        return;
    home_get(&s);
    if (s.on != h.on_shown) {
        h.on_shown = s.on;
        lv_label_set_text(h.on_text, s.on ? "ON" : "OFF");
        ui_tile_style(h.on_key, s.on ? UI_TILE_CYAN : UI_TILE_NORMAL);
    }
    if (s.seq != h.seq_shown || s.locked_s != h.locked_shown) {
        h.seq_shown = s.seq;
        h.locked_shown = s.locked_s;
        show_state(&s);
        if (s.wrong)
            format(t, sizeof t, "Heard: %s    wrong PINs: %d", s.heard[0] ? s.heard : "-", s.wrong);
        else
            format(t, sizeof t, "Heard: %s", s.heard[0] ? s.heard : "-");
        set_text(h.heard, t, UI_FG);
        show_last(&s);
        for (int i = 0; i < 3; i++)
            set_text(h.hist[i], s.hist[i], UI_DIM);
        h.codes_shown = -1;             /* the names may have changed */
    }
    if (h.codes_shown != s.codes || h.card_shown != s.card) {
        char name[HOME_NAME_MAX + 1];

        h.codes_shown = s.codes;
        h.card_shown = s.card;
        for (int i = 0; i < HOME_N; i++) {
            int have = home_name(i, name);

            lv_label_set_text(h.name[i], have ? name : "");
            if (have)
                lv_obj_remove_flag(h.cell[i], LV_OBJ_FLAG_HIDDEN);
            else
                lv_obj_add_flag(h.cell[i], LV_OBJ_FLAG_HIDDEN);
        }
        if (h.sel >= s.codes)
            h.sel = 0;
        h.sel_shown = -1;
    }
    if (h.sel != h.sel_shown) {
        h.sel_shown = h.sel;
        for (int i = 0; i < HOME_N; i++)
            ui_tile_style(h.cell[i], i == h.sel ? UI_TILE_CYAN : UI_TILE_NORMAL);
    }
}

void home_ui_closed(void)
{
    h.root = 0;
}
