/* The DMM page: see dmm_ui.h */
#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"
#include "dmm.h"
#include "dmm_ui.h"
#include "heap_room.h"
#include "lib.h"
#include "menu_ui.h"
#include "popup.h"
#include "radio.h"
#include "theme.h"
#include "warn.h"
#include "sd_paths.h"
#include "lang.h"

#define LEFT_W   376                    /* the text's width, left of the keys */
#define SIDE_X   390
#define KEY_W    82
#define KEY_H    32
#define KEY_DY   36
#define GRAPH_Y  158                    /* the trend, under @top */
#define BUBBLE_MS 5000                  /* the alarm's bubble over the scope */
#define FLASH_MS 400

enum { K_HOLD, K_RESET, K_LOG, K_ALARM, K_HI, K_LO, K_N };

static struct {
    lv_obj_t *root;
    void (*exit)(void);
    lv_obj_t *info, *big, *big_text, *unit, *state, *stats, *alarm, *log, *graph, *key[K_N], *key_text[K_N];
    int top;
    int hold;
    int edit;                           /* 0 none, K_HI or K_LO: the limit the MAIN dial moves */
    int flash;                          /* the readout red, as shown */
    uint32_t seq_shown, rings_seen;
    int64_t *pts;                       /* the trend as shown (the heap, while open) */
    int n, fam;
} h;

static uint32_t bubble_rings_seen;      /* the main screen's: rings said */
static TickType_t bubble_until;

/* ------------------------------------------------------------ keys */

static void set_text(lv_obj_t *o, const char *t, uint32_t colour)
{
    if (strcmp(lv_label_get_text(o), t))
        lv_label_set_text(o, t);
    lv_obj_set_style_text_color(o, ui_c(colour), 0);
}

/* the reading as a value of its family, if there is one */
static int reading(const struct dmm_status *s, int64_t *nano, int *fam)
{
    if (!s->have || !s->r.ok || s->r.ol || s->age_ms >= DMM_STALE_MS)
        return 0;
    *nano = s->r.nano;
    *fam = dmm_family(s->r.unit);
    return 1;
}

static void pick_limit(const struct dmm_status *s, int k)
{
    int hi = k == K_HI, have = hi ? s->al.have_hi : s->al.have_lo, fam;
    int64_t nano;

    if (h.edit == k) {
        h.edit = 0;                     /* let go */
        return;
    }
    if (reading(s, &nano, &fam) && (!have || s->al.fam != fam)) {
        dmm_set_limit(hi, 1, nano, fam);        /* from the reading */
    } else if (!have) {
        menu_ui_note(hi ? tr(STR_DMM_HI_NO_READING_TO) : tr(STR_DMM_LO_NO_READING_TO));
        return;
    }
    h.edit = k;
}

static void on_key(lv_event_t *e)
{
    int k = (int)(intptr_t)lv_event_get_user_data(e);
    int held = lv_event_get_code(e) == LV_EVENT_LONG_PRESSED;
    struct dmm_status s;

    dmm_get(&s);
    switch (k) {
    case K_HOLD:
        h.hold = !h.hold;
        h.seq_shown = 0;
        break;
    case K_RESET:
        dmm_reset();
        menu_ui_note(tr(STR_DMM_MIN_MAX_AVG_RESET));
        break;
    case K_LOG:
        dmm_set_log(!s.log_on);
        break;
    case K_ALARM:
        if (!s.al.on && !s.al.have_hi && !s.al.have_lo)
            menu_ui_note(tr(STR_DMM_ALARM_SET_HI_OR));
        else
            dmm_set_alarm(!s.al.on);
        break;
    case K_HI:
    case K_LO:
        if (held) {                     /* a long touch: the limit off */
            dmm_set_limit(k == K_HI, 0, k == K_HI ? s.al.hi : s.al.lo, s.al.fam);
            if (h.edit == k)
                h.edit = 0;
            menu_ui_note(k == K_HI ? tr(STR_DMM_HI_LIMIT_OFF) : tr(STR_DMM_LO_LIMIT_OFF));
        } else {
            pick_limit(&s, k);
        }
        break;
    }
    h.seq_shown = 0;                    /* shown again at once */
}

static void on_return(lv_event_t *e)
{
    (void)e;
    if (h.exit)
        h.exit();
}

static lv_obj_t *key(int x, int y, int w, int k, const char *name)
{
    lv_obj_t *o = ui_box(h.root, x, y, w, KEY_H);

    ui_tile_style(o, UI_TILE_NORMAL);
    lv_obj_set_style_bg_color(o, ui_c(UI_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, on_key, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)k);
    if (k == K_HI || k == K_LO)
        lv_obj_add_event_cb(o, on_key, LV_EVENT_LONG_PRESSED, (void *)(intptr_t)k);
    h.key[k] = o;
    h.key_text[k] = ui_text(o, &ui_font_bold_16, UI_FG, name);
    lv_obj_center(h.key_text[k]);
    return o;
}

/* ------------------------------------------------------------ the trend */

static void draw_graph(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_draw_line_dsc_t d;
    lv_draw_label_dsc_t t;
    lv_area_t a, ta;
    int64_t lo = 0, hi = 0, span;
    int w, gh, px = 0, py = 0, have_prev = 0;
    char lo_t[24], hi_t[24];

    lv_obj_get_coords(o, &a);
    w = lv_area_get_width(&a) - 8;
    gh = lv_area_get_height(&a) - 8;
    lv_draw_label_dsc_init(&t);
    t.font = &ui_font_semi_10;
    t.color = ui_c(UI_DIM);
    if (!h.pts) {
        t.text = HEAP_NO_ROOM;
        ta = (lv_area_t){ a.x1 + 6, a.y1 + 4, a.x2 - 4, a.y1 + 18 };
        lv_draw_label(layer, &t, &ta);
        return;
    }
    if (!dmm_trend_range(h.pts, h.n, &lo, &hi)) {
        t.text = tr(STR_DMM_THE_LAST_2_MINUTES);
        ta = (lv_area_t){ a.x1 + 6, a.y1 + 4, a.x2 - 4, a.y1 + 18 };
        lv_draw_label(layer, &t, &ta);
        return;
    }
    if (hi - lo < dmm_step(hi > -lo ? hi : lo)) {  /* flat: a band around it */
        int64_t pad = dmm_step(hi > -lo ? hi : lo);

        hi += pad;
        lo -= pad;
    }
    span = hi - lo;
    lv_draw_line_dsc_init(&d);
    d.color = ui_c(UI_CYAN);
    d.width = 2;
    d.round_start = d.round_end = 1;
    for (int i = 0; i < h.n; i++) {
        int x, y;

        if (h.pts[i] == DMM_GAP) {
            have_prev = 0;
            continue;
        }
        x = a.x1 + 4 + (DMM_TREND_N - h.n + i) * w / (DMM_TREND_N - 1);
        y = a.y1 + 4 + (int)((hi - h.pts[i]) / (span / gh + 1));
        if (have_prev) {
            d.p1.x = px;
            d.p1.y = py;
            d.p2.x = x;
            d.p2.y = y;
            lv_draw_line(layer, &d);
        }
        px = x;
        py = y;
        have_prev = 1;
    }
    dmm_show(hi_t, sizeof hi_t, hi, h.fam);
    dmm_show(lo_t, sizeof lo_t, lo, h.fam);
    t.text = hi_t;
    ta = (lv_area_t){ a.x1 + 6, a.y1 + 2, a.x1 + 120, a.y1 + 14 };
    lv_draw_label(layer, &t, &ta);
    t.text = lo_t;
    ta = (lv_area_t){ a.x1 + 6, a.y2 - 13, a.x1 + 120, a.y2 - 1 };
    lv_draw_label(layer, &t, &ta);
    t.text = "2 min";
    t.align = LV_TEXT_ALIGN_RIGHT;
    ta = (lv_area_t){ a.x2 - 60, a.y2 - 13, a.x2 - 6, a.y2 - 1 };
    lv_draw_label(layer, &t, &ta);
}

/* ------------------------------------------------------------ the page */

static lv_obj_t *line(int y, const lv_font_t *font, uint32_t colour)
{
    lv_obj_t *l = ui_text(h.root, font, colour, "");

    lv_obj_set_pos(l, 8, h.top + y);
    lv_obj_set_width(l, LEFT_W);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    return l;
}

void dmm_ui_build(lv_obj_t *root, int top, void (*exit)(void))
{
    memset(&h, 0, sizeof h);
    h.root = root;
    h.exit = exit;
    h.top = top;
    if (heap_room(DMM_TREND_N * sizeof *h.pts))
        h.pts = pvPortMalloc(DMM_TREND_N * sizeof *h.pts);
    dmm_page(1);
    h.info = line(4, &ui_font_semi_14, UI_DIM);
    h.big = ui_text(root, &ui_font_freq_60, UI_FG, "");
    lv_obj_set_pos(h.big, 8, top + 20);
    h.big_text = ui_text(root, &ui_font_bold_28, UI_FG, "");
    lv_obj_set_pos(h.big_text, 8, top + 34);
    h.unit = ui_text(root, &ui_font_bold_28, UI_FG, "");
    h.state = line(84, &ui_font_semi_14, UI_DIM);
    h.stats = line(102, &ui_font_semi_14, UI_FG);
    h.alarm = line(120, &ui_font_semi_14, UI_DIM);
    h.log = line(138, &ui_font_semi_14, UI_DIM);
    h.graph = ui_box(root, 4, top + GRAPH_Y, LEFT_W, LV_VER_RES - 23 - 6 - (top + GRAPH_Y));
    ui_panel_style(h.graph, 4, UI_PANEL, UI_PANEL, UI_EDGE);
    lv_obj_add_event_cb(h.graph, draw_graph, LV_EVENT_DRAW_MAIN_END, 0);
    key(SIDE_X, top + 4, KEY_W, K_HOLD, tr(STR_DMM_HOLD));
    key(SIDE_X, top + 4 + KEY_DY, KEY_W, K_RESET, tr(STR_DMM_RESET));
    key(SIDE_X, top + 4 + 2 * KEY_DY, KEY_W, K_LOG, tr(STR_DMM_LOG));
    key(SIDE_X, top + 4 + 3 * KEY_DY, KEY_W, K_ALARM, tr(STR_DMM_ALARM));
    key(SIDE_X, top + 4 + 4 * KEY_DY, 40, K_HI, tr(STR_DMM_HI));
    key(SIDE_X + 42, top + 4 + 4 * KEY_DY, 40, K_LO, tr(STR_DMM_LO));
    {
        lv_obj_t *r = ui_box(root, LV_HOR_RES - 10 - UI_POPUP_RETURN_W, LV_VER_RES - 23 - UI_POPUP_RETURN_H - 6,
                             UI_POPUP_RETURN_W, UI_POPUP_RETURN_H);

        ui_tile_style(r, UI_TILE_NORMAL);
        lv_obj_set_style_bg_color(r, ui_c(UI_PRESSED), LV_STATE_PRESSED);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(r, on_return, LV_EVENT_CLICKED, 0);
        ui_return_icon(r);
    }
    h.rings_seen = dmm_alarm_rings((char[48]){ 0 }, (char[48]){ 0 });
    dmm_ui_update();
}

/* the big readout: the value (digits) or a word, the unit after it */
static void show_big(const char *digits, const char *word, const char *unit, uint32_t colour)
{
    const char *d = digits && digits[0] == '+' ? digits + 1 : digits;

    set_text(h.big, d ? d : "", colour);
    set_text(h.big_text, word ? word : "", colour);
    set_text(h.unit, unit, colour);
    if (d) {
        lv_obj_remove_flag(h.big, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(h.big_text, LV_OBJ_FLAG_HIDDEN);
        lv_obj_update_layout(h.big);
        lv_obj_align_to(h.unit, h.big, LV_ALIGN_OUT_RIGHT_BOTTOM, 10, 9);     /* on the digits' baseline */
    } else {
        lv_obj_add_flag(h.big, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(h.big_text, LV_OBJ_FLAG_HIDDEN);
        lv_obj_update_layout(h.big_text);
        lv_obj_align_to(h.unit, h.big_text, LV_ALIGN_OUT_RIGHT_BOTTOM, 10, 0);
    }
}

static void show_reading(const struct dmm_status *s, int flash)
{
    char t[96], fl[48];
    int fresh = s->have && s->age_ms < DMM_STALE_MS;
    uint32_t colour = !fresh ? UI_FAINT : flash ? UI_RED : UI_FG;

    if (!s->on) {
        show_big(0, "----", "", UI_FAINT);
        set_text(h.info, s->no_mem ? HEAP_NO_ROOM : tr(STR_DMM_STARTING), s->no_mem ? UI_RED : UI_DIM);
        return;
    }
    if (!s->have) {
        show_big(0, "----", "", UI_FAINT);
        set_text(h.info, tr(STR_DMM_NO_ANSWER_FROM_THE), UI_DIM);
        return;
    }
    if (!s->r.ok) {
        show_big(0, tr(STR_DMM_NO_METER), "", colour);
        format(t, sizeof t, tr(STR_DMM_BRIDGE), dmm_why_name(s->r.why));
        set_text(h.info, t, UI_AMBER);
        return;
    }
    dmm_flags_text(fl, sizeof fl, s->r.flags, ' ');
    format(t, sizeof t, "%s%s   %s   %s", h.hold ? tr(STR_DMM_HOLD_2) : "", dmm_fn_name(s->r.fn),
           s->r.meter[0] ? s->r.meter : tr(STR_DMM_METER), fl);
    set_text(h.info, t, s->r.flags & DMM_FL_LOWBAT ? UI_AMBER : h.hold ? UI_CYAN : UI_DIM);
    if (s->r.ol || strlen(s->r.val) > 9)
        show_big(0, s->r.val, dmm_unit_name(s->r.unit), colour);
    else
        show_big(s->r.val, 0, dmm_unit_name(s->r.unit), colour);
}

static void show_state(const struct dmm_status *s)
{
    char t[96];
    uint32_t colour = UI_GREEN;

    if (!s->on) {
        t[0] = 0;
    } else if (!s->wifi) {
        format(t, sizeof t, tr(STR_DMM_SET_WLAN_SET), s->err[0] ? s->err : tr(STR_DMM_WI_FI_NOT_CONNECTED));
        colour = UI_RED;
    } else if (!s->have || s->age_ms >= DMM_STALE_MS) {
        uint32_t age = s->age_ms / 1000;

        if (s->have)
            format(t, sizeof t, tr(STR_DMM_STALE_S), s->host, (unsigned)s->port, (unsigned long)age,
                   s->err[0] ? ": " : "", s->err);
        else
            format(t, sizeof t, "%s:%u: %s", s->host, (unsigned)s->port, s->err[0] ? s->err : tr(STR_DMM_ASKING));
        colour = s->have || s->err[0] ? UI_RED : UI_DIM;
    } else {
        format(t, sizeof t, tr(STR_DMM_OK), s->host, (unsigned)s->port, s->err[0] ? tr(STR_DMM_LAST) : "",
               s->err, s->err[0] ? ")" : "");
    }
    if (s->on && s->cfg_bad)
        format(t + strlen(t), (int)sizeof t - (int)strlen(t), "  DMM.TXT: lines skipped");
    set_text(h.state, t, colour);
}

static void show_figures(const struct dmm_status *s)
{
    char t[120], a[24], b[24], c[24];

    if (!s->st.n) {
        set_text(h.stats, tr(STR_DMM_MIN_MAX_AVG), UI_DIM);
    } else {
        dmm_show(a, sizeof a, s->st.min, s->st.fam);
        dmm_show(b, sizeof b, s->st.max, s->st.fam);
        dmm_show(c, sizeof c, s->st.mean, s->st.fam);
        format(t, sizeof t, tr(STR_DMM_MIN_MAX_AVG_N), a, b, c, (unsigned long)s->st.n);
        set_text(h.stats, t, UI_FG);
    }
    a[0] = b[0] = 0;
    if (s->al.have_hi)
        dmm_show(a, sizeof a, s->al.hi, s->al.fam);
    if (s->al.have_lo)
        dmm_show(b, sizeof b, s->al.lo, s->al.fam);
    format(t, sizeof t, tr(STR_DMM_ALARM_HI_LO), s->al.on ? tr(STR_DMM_ON) : tr(STR_DMM_OFF), h.edit == K_HI ? ">" : "",
           s->al.have_hi ? a : tr(STR_DMM_OFF_2), h.edit == K_HI ? "<" : "", h.edit == K_LO ? ">" : "",
           s->al.have_lo ? b : tr(STR_DMM_OFF_2), h.edit == K_LO ? "<" : "",
           s->al.state == DMM_AL_HIGH ? tr(STR_DMM_HIGH) : s->al.state == DMM_AL_LOW ? tr(STR_DMM_LOW) : "");
    set_text(h.alarm, t, h.edit ? UI_AMBER : s->al.state ? UI_RED : s->al.on ? UI_GREEN : UI_DIM);
    if (s->log_note[0] && !s->log_on)
        format(t, sizeof t, tr(STR_DMM_LOG_STOPPED), s->log_note);
    else if (s->log_on && !sdp_path(SDP_DMM, SDP_AT_WRITE, a, sizeof a))
        format(t, sizeof t, tr(STR_DMM_LOG_ON), a, s->log_name[0] ? s->log_name : "...",
               (unsigned long)s->log_rows, s->log_waiting ? tr(STR_DMM_WAITING) : "");
    else
        format(t, sizeof t, tr(STR_DMM_LOG_OFF));
    set_text(h.log, t, s->log_note[0] && !s->log_on ? UI_RED : s->log_on ? UI_GREEN : UI_DIM);
}

static void show_keys(const struct dmm_status *s)
{
    ui_tile_style(h.key[K_HOLD], h.hold ? UI_TILE_CYAN : UI_TILE_NORMAL);
    ui_tile_style(h.key[K_LOG], s->log_on ? UI_TILE_CYAN : UI_TILE_NORMAL);
    ui_tile_style(h.key[K_ALARM], s->al.on ? UI_TILE_CYAN : UI_TILE_NORMAL);
    ui_tile_style(h.key[K_HI], h.edit == K_HI ? UI_TILE_AMBER : s->al.have_hi ? UI_TILE_CYAN : UI_TILE_NORMAL);
    ui_tile_style(h.key[K_LO], h.edit == K_LO ? UI_TILE_AMBER : s->al.have_lo ? UI_TILE_CYAN : UI_TILE_NORMAL);
}

void dmm_ui_update(void)
{
    struct dmm_status st, *s = &st;
    char a[48], b[48];
    uint32_t rings;
    int out, flash, moved;

    if (!h.root)
        return;
    dmm_get(s);
    rings = dmm_alarm_rings(a, b);
    if (rings > h.rings_seen && a[0])   /* the alarm rang: a note on the page */
        menu_ui_note(a);
    h.rings_seen = rings;
    out = s->al.on && s->al.state != DMM_AL_IN;
    flash = out && (xTaskGetTickCount() / pdMS_TO_TICKS(FLASH_MS)) % 2;
    moved = s->seq != h.seq_shown;      /* at least each poll: the trend moves */
    if (!moved && flash == h.flash)
        return;
    h.seq_shown = s->seq;
    h.flash = flash;
    if (!h.hold) {
        show_reading(s, flash);
        if (h.pts && moved) {
            h.n = dmm_trend(h.pts, DMM_TREND_N, &h.fam);
            lv_obj_invalidate(h.graph);
        }
    } else if (out) {
        show_reading(s, flash);         /* held, but the alarm is seen */
    }
    show_state(s);
    show_figures(s);
    show_keys(s);
}

void dmm_ui_closed(void)
{
    dmm_page(0);
    if (h.pts)
        vPortFree(h.pts);
    h.pts = 0;
    h.root = 0;
    h.edit = 0;
}

void dmm_ui_dial(int steps)
{
    struct dmm_status st, *s = &st;
    int hi = h.edit == K_HI, fam;
    int64_t v, ref, nano;

    if (!h.root || !h.edit)
        return;
    dmm_get(s);
    v = hi ? s->al.hi : s->al.lo;
    ref = v < 0 ? -v : v;
    if (reading(s, &nano, &fam) && fam == s->al.fam && (nano < 0 ? -nano : nano) > ref)
        ref = nano < 0 ? -nano : nano;
    v += steps * dmm_step(ref);
    dmm_set_limit(hi, 1, v, s->al.fam);
    h.seq_shown = 0;
}

int dmm_ui_back(void)
{
    if (!h.root || !h.edit)
        return 0;
    h.edit = 0;
    h.seq_shown = 0;
    return 1;
}

void dmm_ui_tick(void)
{
    char a[48], b[48];
    uint32_t rings = dmm_alarm_rings(a, b);
    TickType_t now = xTaskGetTickCount();

    /* a ring since the last look (the count starts again at 0 when the
     * poll starts again); the page says it itself */
    if (rings > bubble_rings_seen && !h.root && a[0] && !radio_tx.on) {
        ui_warn_show(a, b, 0);          /* not over the transmit warnings */
        bubble_until = now + pdMS_TO_TICKS(BUBBLE_MS);
    }
    bubble_rings_seen = rings;
    if (bubble_until && (int32_t)(now - bubble_until) >= 0) {
        bubble_until = 0;
        if (!radio_tx.on)
            ui_warn_hide();
    }
}
