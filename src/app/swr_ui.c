/* The SWR page: see swr_ui.h. It only reads the backend; its sweep keys
 * are locked and call nothing but a note. */
#include "lib.h"
#include "menu_ui.h"
#include "meters.h"
#include "popup.h"
#include "radio.h"
#include "radio_ui.h"
#include "theme.h"
#include "swr_ui.h"
#include "lang.h"

#define COL_X   (LV_HOR_RES - 10 - UI_POPUP_RETURN_W)
#define G_X     44                      /* the graph */
#define G_W     324
#define G_H     100
#define MARK    7                       /* the last transmission's mark */
#define LOCKED  "locked: bench check first"

static struct {
    lv_obj_t *root, *head, *swr, *po, *mark, *lo, *hi, *none;
    int g_y;
    int last_shown, mark_x, mark_y;
    uint32_t hz_shown, lo_shown, hi_shown;
    char swr_text[24], po_text[32], none_text[40];
    void (*exit)(void);
} s;

static void on_return(lv_event_t *e)
{
    (void)e;
    if (s.exit)
        s.exit();
}

/* STEP, BAR, START: the sweep transmits, so they only say why not */
static void on_locked(lv_event_t *e)
{
    (void)e;
    menu_ui_note(LOCKED);
}

static lv_obj_t *key(int x, int y, int w, int h, lv_event_cb_t cb, int locked)
{
    lv_obj_t *k = ui_box(s.root, x, y, w, h);

    ui_tile_style(k, locked ? UI_TILE_OFF : UI_TILE_NORMAL);
    if (!locked)
        lv_obj_set_style_bg_color(k, ui_c(UI_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, 0);
    return k;
}

/* a line across the graph at SWR @name, position @pos on stock's scale */
static void grid(int pos, const char *name)
{
    int y = s.g_y + G_H - pos * G_H / METERS_FULL;
    lv_obj_t *l = ui_box(s.root, G_X, y, G_W, 1);

    lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(l, ui_c(pos ? UI_EDGE_DIM : UI_EDGE), 0);
    l = ui_text(s.root, &ui_font_semi_12, pos >= 333 ? UI_RED : UI_DIM, name);
    lv_obj_set_pos(l, 8, y - 7);
}

void swr_ui_build(lv_obj_t *root, int top, void (*exit)(void))
{
    static const uint16_t names[3] = { STR_SWR_STEP, STR_SWR_BAR, STR_SWR_START };
    lv_obj_t *k, *l;

    s.root = root;
    s.exit = exit;
    s.g_y = top + 72;
    s.last_shown = -1;
    s.hz_shown = s.lo_shown = s.hi_shown = 0xFFFFFFFFu;
    s.mark_x = s.mark_y = -1;
    s.swr_text[0] = s.po_text[0] = s.none_text[0] = 0;

    s.head = ui_text(root, &ui_font_semi_14, UI_DIM, "");
    lv_obj_set_pos(s.head, 10, top + 6);
    s.swr = ui_text(root, &ui_font_bold_28, UI_FG, "");
    lv_obj_set_pos(s.swr, 10, top + 26);
    s.po = ui_text(root, &ui_font_semi_14, UI_FG, "");
    lv_obj_set_pos(s.po, 170, top + 36);

    /* the graph: SWR up stock's scale (ui/meter.c), the band across */
    l = ui_box(root, G_X, s.g_y, 1, G_H + 1);
    lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(l, ui_c(UI_EDGE), 0);
    grid(0, "1");
    grid(200, "1.5");
    grid(333, "2");
    grid(500, "3");
    grid(METERS_FULL, tr(STR_SWR_INF));
    s.lo = ui_text(root, &ui_font_semi_12, UI_DIM, "");
    lv_obj_set_pos(s.lo, G_X, s.g_y + G_H + 3);
    s.hi = ui_text(root, &ui_font_semi_12, UI_DIM, "");
    lv_obj_align(s.hi, LV_ALIGN_TOP_RIGHT, -(LV_HOR_RES - G_X - G_W), s.g_y + G_H + 3);
    s.none = ui_text(root, &ui_font_semi_14, UI_DIM, "");
    lv_obj_align(s.none, LV_ALIGN_TOP_MID, G_X + G_W / 2 - LV_HOR_RES / 2, s.g_y + G_H / 2 - 30);
    s.mark = ui_box(root, 0, 0, MARK, MARK);
    lv_obj_set_style_bg_opa(s.mark, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s.mark, ui_c(UI_AMBER), 0);
    lv_obj_set_style_radius(s.mark, MARK / 2, 0);
    lv_obj_add_flag(s.mark, LV_OBJ_FLAG_HIDDEN);
    l = ui_text(root, &ui_font_semi_12, UI_AMBER, "Sweep transmits: " LOCKED);
    lv_obj_set_pos(l, 10, s.g_y + G_H + 20);

    /* the sweep's keys, locked */
    for (int i = 0; i < 3; i++) {
        k = key(COL_X, top + 6 + i * 42, UI_POPUP_RETURN_W, UI_POPUP_RETURN_H, on_locked, 1);
        lv_obj_center(ui_text(k, &ui_font_bold_16, UI_FAINT, tr_id(names[i])));
    }
    l = ui_text(root, &ui_font_semi_12, UI_DIM, tr(STR_SWR_LOCKED_BENCH_CHECK_FIRST));
    lv_obj_set_pos(l, COL_X + 4, top + 132);
    lv_obj_update_layout(root);
    k = key(COL_X, lv_obj_get_height(root) - UI_POPUP_RETURN_H - 4, UI_POPUP_RETURN_W,
            UI_POPUP_RETURN_H, on_return, 0);
    ui_return_icon(k);
    swr_ui_update();
}

void swr_ui_closed(void)
{
    s.root = 0;
}

static void set_text(lv_obj_t *l, char *shown, int size, const char *text)
{
    if (strcmp(text, shown)) {
        format(shown, size, "%s", text);
        lv_label_set_text(l, text);
    }
}

/* "145.5000" */
static void mhz(char *t, int size, uint32_t hz)
{
    format(t, size, "%lu.%04lu", (unsigned long)(hz / 1000000), (unsigned long)(hz / 100 % 10000));
}

void swr_ui_update(void)
{
    char t[48], f[16], v[16];
    int on = radio_tx.on != 0;
    int band = on ? radio.band : radio_tx.band;
    uint32_t hz = on ? radio.hz : radio_tx.hz, lo = 0, hi = 0;
    int forl = radio_tx.now[0], g = radio_tx_gamma(band, forl, radio_tx.now[1]);
    enum meters_last last = meters_last(on, hz, forl, g);
    int x = -1, y = -1;

    if (!s.root)
        return;
    if ((int)last != s.last_shown || hz != s.hz_shown) {
        s.last_shown = (int)last;
        s.hz_shown = hz;
        mhz(f, sizeof f, hz);
        if (last == METERS_LAST_NONE)
            format(t, sizeof t, tr(STR_SWR_NO_TRANSMISSION_SINCE_POWE));
        else
            format(t, sizeof t, "%s  %s MHz", on ? tr(STR_SWR_TRANSMITTING_LIVE) : tr(STR_SWR_LAST_TRANSMISSION), f);
        lv_label_set_text(s.head, t);
        lv_obj_set_style_text_color(s.head, ui_c(on ? UI_RED : UI_DIM), 0);
    }

    /* its SWR and power, from the same readings */
    switch (last) {
    case METERS_LAST_NONE:
        set_text(s.swr, s.swr_text, sizeof s.swr_text, tr(STR_SWR_SWR));
        set_text(s.po, s.po_text, sizeof s.po_text, tr(STR_SWR_NOTHING_MEASURED_YET));
        break;
    case METERS_LAST_NOCAL:
        set_text(s.swr, s.swr_text, sizeof s.swr_text, tr(STR_SWR_SWR));
        set_text(s.po, s.po_text, sizeof s.po_text, tr(STR_SWR_NO_SWR_CALIBRATION_THERE));
        break;
    case METERS_LAST_LOW:
        set_text(s.swr, s.swr_text, sizeof s.swr_text, tr(STR_SWR_SWR));
        set_text(s.po, s.po_text, sizeof s.po_text, tr(STR_SWR_TOO_LITTLE_POWER_AT));
        break;
    default:
        format(t, sizeof t, tr(STR_SWR_SWR_2), meters_swr_text(v, sizeof v, radio_tx_swr_x10(g)));
        set_text(s.swr, s.swr_text, sizeof s.swr_text, forl > METERS_FORL_MIN || !on ? t : tr(STR_SWR_SWR));
        format(t, sizeof t, tr(STR_SWR_PO), meters_milli_text(v, sizeof v, radio_tx_po_mw(band, forl), 2, "W"),
               on ? tr(STR_SWR_NOW) : tr(STR_SWR_AT_ITS_END));
        set_text(s.po, s.po_text, sizeof s.po_text, t);
        break;
    }

    /* the graph: the band the radio is on now */
    if (!radio_ui_band_edges(radio_want_hz ? radio_want_hz : radio.hz, &lo, &hi))
        lo = hi = 0;
    if (lo != s.lo_shown || hi != s.hi_shown) {
        s.lo_shown = lo;
        s.hi_shown = hi;
        mhz(f, sizeof f, lo);
        lv_label_set_text(s.lo, hi ? f : "");
        mhz(f, sizeof f, hi);
        lv_label_set_text(s.hi, hi ? f : "");
    }
    if ((last == METERS_LAST_OK || last == METERS_LAST_LIVE) && g >= 0 && forl > METERS_FORL_MIN) {
        x = meters_graph_x(hz, lo, hi, G_W);
        if (x >= 0)
            y = s.g_y + G_H - meters_swr_pos(g) * G_H / METERS_FULL;
    }
    set_text(s.none, s.none_text, sizeof s.none_text,
             !hi ? tr(STR_SWR_GENE_NO_BAND_HERE)
             : (last == METERS_LAST_OK || last == METERS_LAST_LIVE) && x < 0 ? tr(STR_SWR_NOT_ON_THIS_BAND)
             : "");
    if (x != s.mark_x || y != s.mark_y) {
        s.mark_x = x;
        s.mark_y = y;
        if (x < 0)
            lv_obj_add_flag(s.mark, LV_OBJ_FLAG_HIDDEN);
        else {
            lv_obj_set_pos(s.mark, G_X + x - MARK / 2, y - MARK / 2);
            lv_obj_remove_flag(s.mark, LV_OBJ_FLAG_HIDDEN);
        }
    }
}
