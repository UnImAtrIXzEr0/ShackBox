/* The AUDIO page: see audio_ui.h */
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "af_scope.h"
#include "audio_spec.h"
#include "audio_ui.h"
#include "heap_room.h"
#include "memory.h"
#include "menu_ui.h"
#include "page_mem.h"
#include "popup.h"
#include "radio.h"
#include "theme.h"
#include "lang.h"

#define RING_N   8192                   /* 0.5 s of the feed: the widest trace and its trigger */
#define COLS     128                    /* the spectrum's columns, 3 pixels each */
#define COL_W    3
#define X0       10
#define W        (COLS * COL_W)
#define SP_Y     44                     /* the spectrum */
#define SP_H     70
#define WF_Y     128                    /* the waterfall */
#define WF_H     44
#define OS_Y     176                    /* the oscilloscope */
#define OS_H     66
#define KEYS_X   (LV_HOR_RES - 70)
#define RANGE10  600                    /* 60 dB under REF shown */
#define SPEC_MS  100
#define SCOPE_MS 50
#define LEVEL_MS 200
#define LEVEL_N  1600                   /* the level over 100 ms */
#define BAR_W    120
#define TRIG_TH  100                    /* the trigger: from under -100 (-50 dBFS) */
#define RGB565(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
#define C_BG     RGB565(6, 9, 14)
#define C_GRID   RGB565(28, 42, 58)
#define C_FILL   RGB565(16, 90, 120)
#define C_TRACE  RGB565(64, 206, 236)
#define C_SCOPE  RGB565(96, 220, 140)

/* static: the radio task writes it at every sample (audio_ui_sample), the
 * page open or not; freed under it, a write in flight would land in
 * whatever the heap gave out next */
static int16_t ring[RING_N];
static volatile uint32_t ring_w;

/* the page's own, from the heap while it is open (page_mem.h): the three
 * pictures, and the copies of the newest audio they are drawn from */
struct audio_mem {
    uint16_t sp_px[SP_H * W], wf_px[WF_H * W], os_px[OS_H * W];
    int16_t scope_x[RING_N], spec_x[AUDIO_SPEC_N], level_x[LEVEL_N];
};
static struct audio_mem *m;             /* 0: closed, or refused (HEAP_NO_ROOM shown) */
static uint16_t palette[256];

/* kept while the radio is on */
static int span8;                       /* 0: 0-4 kHz, 1: 0-8 kHz */
static int ref_i;                       /* REF: refs[] */
static int time_i = 1;                  /* TIME: samples a pixel, steps[] */
static const int refs[] = { 0, -100, -200, -300, -400 };
static const int ref_gain[] = { 256, 810, 2560, 8095, 25600 };     /* 10^(-ref/20), Q8 */
static const int steps[] = { 1, 2, 4, 8 };

enum { K_SPAN, K_REF, K_TIME, K_NOTCH, K_N };

static struct {
    lv_obj_t *root, *sp, *wf, *os, *level, *bar, *bar_peak, *status, *scale[9];
    lv_obj_t *value[K_N];
    void (*exit)(void);
    TickType_t spec_at, scope_at, level_at;
    int16_t smooth[COLS];
    int have_smooth;
    char status_shown[40], value_shown[K_N][12];
} a;

void audio_ui_sample(int16_t s)
{
    ring[ring_w % RING_N] = s;
    __asm__ volatile("" ::: "memory");  /* the sample in place before the count */
    ring_w++;
}

/* the newest @n samples, oldest first */
static void newest(int16_t *out, int n)
{
    uint32_t w = ring_w;

    for (int i = 0; i < n; i++)
        out[i] = ring[(w - (uint32_t)n + (uint32_t)i) % RING_N];
}

/* dark blue, blue, cyan, yellow, white (as the FT8 page's) */
static void make_palette(void)
{
    static const uint8_t stop[5][3] = { { 0, 0, 24 }, { 0, 40, 170 }, { 0, 200, 220 }, { 250, 220, 0 },
                                        { 255, 255, 255 } };

    for (int i = 0; i < 256; i++) {
        int s = i * 4 / 256, t = i * 4 % 256;
        const uint8_t *p = stop[s], *q = stop[s + 1];

        palette[i] = RGB565(p[0] + (q[0] - p[0]) * t / 256, p[1] + (q[1] - p[1]) * t / 256,
                            p[2] + (q[2] - p[2]) * t / 256);
    }
}

/* ------------------------------------------------------------ drawing */

static void fill_rows(uint16_t *px, int y0, int y1, int x, uint16_t c)
{
    for (int y = y0; y <= y1; y++)
        px[y * W + x] = c;
}

static void spectrum(void)
{
    int16_t *x = m->spec_x;
    uint16_t *sp_px = m->sp_px, *wf_px = m->wf_px;
    int16_t db[AUDIO_SPEC_N / 2], cols[COLS];
    int ref = refs[ref_i], kdiv = span8 ? 8 : 4;

    newest(x, AUDIO_SPEC_N);
    audio_spec(x, db, span8 ? 256 : 128);
    af_columns(db, span8 ? 256 : 128, COLS, cols);
    for (int c = 0; c < COLS; c++)      /* the trace a little steadier */
        a.smooth[c] = a.have_smooth ? (int16_t)((a.smooth[c] + cols[c]) / 2) : cols[c];
    a.have_smooth = 1;
    /* the spectrum: grid, then each column filled under its top */
    for (int i = 0; i < SP_H * W; i++)
        sp_px[i] = C_BG;
    for (int g = 1; g < RANGE10 / 100; g++)
        for (int i = 0; i < W; i++)
            sp_px[(g * (SP_H - 1) / (RANGE10 / 100)) * W + i] = C_GRID;
    for (int k = 1; k < kdiv; k++)
        fill_rows(sp_px, 0, SP_H - 1, k * W / kdiv, C_GRID);
    for (int c = 0; c < COLS; c++) {
        int top = af_row(a.smooth[c], ref, RANGE10, SP_H);

        for (int i = 0; i < COL_W; i++) {
            if (top < SP_H - 1)
                fill_rows(sp_px, top + 1, SP_H - 1, c * COL_W + i, C_FILL);
            sp_px[top * W + c * COL_W + i] = C_TRACE;
        }
    }
    lv_obj_invalidate(a.sp);
    /* the waterfall: a row on top, the others down one; REF white, 60 dB under it dark */
    memmove(wf_px + W, wf_px, sizeof m->wf_px - W * sizeof wf_px[0]);
    for (int c = 0; c < COLS; c++) {
        int v = (cols[c] - (ref - RANGE10)) * 255 / RANGE10;
        uint16_t col = palette[v < 0 ? 0 : v > 255 ? 255 : v];

        for (int i = 0; i < COL_W; i++)
            wf_px[c * COL_W + i] = col;
    }
    lv_obj_invalidate(a.wf);
}

static void oscilloscope(void)
{
    int16_t *x = m->scope_x;
    uint16_t *os_px = m->os_px;
    int step = steps[time_i], need = W * step, start, gain = ref_gain[ref_i], mid = OS_H / 2;
    int prev_y = mid;

    newest(x, RING_N);
    start = af_trigger(x, RING_N, need, TRIG_TH);
    for (int i = 0; i < OS_H * W; i++)
        os_px[i] = C_BG;
    for (int i = 0; i < W; i++) {
        os_px[mid * W + i] = C_GRID;
        os_px[(OS_H / 4) * W + i] = os_px[(OS_H * 3 / 4) * W + i] = (i & 3) ? C_BG : C_GRID;
    }
    for (int k = 1; k < 4; k++)
        for (int y = 0; y < OS_H; y += 4)
            os_px[y * W + k * W / 4] = C_GRID;
    for (int i = 0; i < W; i++) {       /* each pixel its samples' low to high */
        int lo = 1 << 30, hi = -(1 << 30);

        for (int k = 0; k < step; k++) {
            int y = mid - (int)((int64_t)x[start + i * step + k] * gain * (mid - 1) / (32768 * 256));

            y = y < 0 ? 0 : y > OS_H - 1 ? OS_H - 1 : y;
            lo = y < lo ? y : lo;
            hi = y > hi ? y : hi;
        }
        if (i) {                        /* joined to the last pixel's */
            lo = prev_y < lo ? prev_y : lo;
            hi = prev_y > hi ? prev_y : hi;
        }
        fill_rows(os_px, lo, hi, i, C_SCOPE);
        prev_y = (lo + hi) / 2;
    }
    lv_obj_invalidate(a.os);
}

static void level(void)
{
    int16_t *x = m->level_x;
    char t[48];
    int peak, rms, w, pw;

    newest(x, LEVEL_N);
    af_level(x, LEVEL_N, &peak, &rms);
    if (peak == AF_SILENT)
        lv_snprintf(t, sizeof t, tr(STR_AUDIO_PEAK_RMS_DBFS));
    else
        lv_snprintf(t, sizeof t, tr(STR_AUDIO_PEAK_RMS_DBFS_2), (peak - 5) / 10, rms == AF_SILENT ? -99 : (rms - 5) / 10);
    lv_label_set_text(a.level, t);
    /* the bar: -60 to 0 dBFS, the RMS filled, the peak a mark */
    w = rms == AF_SILENT ? 0 : (rms + 600) * BAR_W / 600;
    pw = peak == AF_SILENT ? 0 : (peak + 600) * BAR_W / 600;
    w = w < 0 ? 0 : w > BAR_W ? BAR_W : w;
    pw = pw < 0 ? 0 : pw > BAR_W - 2 ? BAR_W - 2 : pw;
    lv_obj_set_width(a.bar, w ? w : 1);
    lv_obj_set_style_bg_color(a.bar, ui_c(peak > -10 ? UI_RED : UI_GREEN), 0);
    lv_obj_set_x(a.bar_peak, pw);
}

/* ------------------------------------------------------------ the keys */

static void value_text(int k, char *t, int size)
{
    switch (k) {
    case K_SPAN: lv_snprintf(t, size, "%d kHz", span8 ? 8 : 4); break;
    case K_REF: lv_snprintf(t, size, "%d dB", refs[ref_i] / 10); break;
    case K_TIME: lv_snprintf(t, size, "%d ms", W * steps[time_i] / 16); break;
    default:
        lv_snprintf(t, size, "%s", !radio_func_ok(RADIO_FUNC_NOTCH, radio.mode) ? "--"
                                   : radio.notch ? tr(STR_AUDIO_ON) : tr(STR_AUDIO_OFF));
        break;
    }
}

static void scale_texts(void)
{
    int kdiv = span8 ? 8 : 4;

    for (int i = 0; i < 9; i++) {
        char t[8];

        if (i > kdiv) {
            lv_obj_add_flag(a.scale[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_snprintf(t, sizeof t, i == kdiv ? "%d kHz" : "%d", i);
        lv_label_set_text(a.scale[i], t);
        lv_obj_clear_flag(a.scale[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_update_layout(a.scale[i]);
        {
            int x = X0 + i * W / kdiv, lw = lv_obj_get_width(a.scale[i]);

            lv_obj_set_x(a.scale[i], i == 0 ? x : i == kdiv ? x - lw : x - lw / 2);
        }
    }
}

static void on_key(lv_event_t *e)
{
    int k = (int)(intptr_t)lv_event_get_user_data(e);

    switch (k) {
    case K_SPAN:
        span8 = !span8;
        a.have_smooth = 0;
        memset(m->wf_px, 0, sizeof m->wf_px);
        scale_texts();
        break;
    case K_REF:
        ref_i = (ref_i + 1) % (int)(sizeof refs / sizeof refs[0]);
        break;
    case K_TIME:
        time_i = (time_i + 1) % (int)(sizeof steps / sizeof steps[0]);
        break;
    default:
        if (!radio_func_ok(RADIO_FUNC_NOTCH, radio.mode))
            menu_ui_note(tr(STR_AUDIO_NOTCH_NOT_IN_THIS));
        else
            radio_want_notch = !radio.notch;
        break;
    }
}

static void on_return(lv_event_t *e)
{
    (void)e;
    if (a.exit)
        a.exit();
}

static lv_obj_t *key(int y, int h, lv_event_cb_t cb, intptr_t arg)
{
    lv_obj_t *k = ui_box(a.root, KEYS_X, y, 64, h);

    ui_tile_style(k, UI_TILE_NORMAL);
    lv_obj_set_style_bg_color(k, ui_c(UI_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, (void *)arg);
    return k;
}

static lv_obj_t *canvas(uint16_t *px, int y, int h)
{
    lv_obj_t *c = lv_canvas_create(a.root);

    lv_canvas_set_buffer(c, px, W, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(c, X0, y);
    return c;
}

void audio_ui_build(lv_obj_t *root, int top, void (*exit)(void))
{
    static const uint16_t names[K_N] = { STR_AUDIO_SPAN, STR_AUDIO_REF, STR_AUDIO_TIME, STR_AUDIO_NOTCH };
    lv_obj_t *l, *bg;

    (void)top;
    memset(&a, 0, sizeof a);
    a.root = root;
    a.exit = exit;
    a.status = ui_text(root, &ui_font_semi_14, UI_DIM, "");    /* the title's line, left */
    lv_obj_set_pos(a.status, 8, 3);
    if (!m && !(m = page_mem_take(sizeof *m, "audio page"))) {
        lv_obj_set_pos(ui_text(root, &ui_font_semi_14, UI_RED, HEAP_NO_ROOM), X0, 60);
        ui_return_icon(key(24, UI_POPUP_RETURN_H, on_return, 0));
        return;                         /* nothing drawn, the feed left off */
    }
    if (!palette[255])
        make_palette();
    memset(m->wf_px, 0, sizeof m->wf_px);
    for (int i = 0; i < SP_H * W; i++)
        m->sp_px[i] = C_BG;
    for (int i = 0; i < OS_H * W; i++)
        m->os_px[i] = C_BG;
    a.level = ui_text(root, &ui_font_semi_14, UI_FG, "");
    lv_obj_set_pos(a.level, X0, 24);
    bg = ui_box(root, X0 + W - BAR_W, 29, BAR_W, 8);
    lv_obj_set_style_bg_opa(bg, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(bg, ui_c(UI_EDGE_DIM), 0);
    a.bar = ui_box(bg, 0, 0, 1, 8);
    lv_obj_set_style_bg_opa(a.bar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(a.bar, ui_c(UI_GREEN), 0);
    a.bar_peak = ui_box(bg, 0, 0, 2, 8);
    lv_obj_set_style_bg_opa(a.bar_peak, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(a.bar_peak, ui_c(UI_FG), 0);
    a.sp = canvas(m->sp_px, SP_Y, SP_H);
    for (int i = 0; i < 9; i++) {
        a.scale[i] = ui_text(root, &ui_font_semi_12, UI_DIM, "");
        lv_obj_set_y(a.scale[i], SP_Y + SP_H);
    }
    scale_texts();
    a.wf = canvas(m->wf_px, WF_Y, WF_H);
    a.os = canvas(m->os_px, OS_Y, OS_H);
    for (int k = 0; k < K_N; k++) {
        lv_obj_t *b = key(24 + k * 44, 40, on_key, k);

        l = ui_text(b, &ui_font_semi_12, UI_DIM, tr_id(names[k]));
        lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 2);
        a.value[k] = ui_text(b, &ui_font_bold_16, UI_FG, "");
        lv_obj_align(a.value[k], LV_ALIGN_BOTTOM_MID, 0, -2);
    }
    ui_return_icon(key(24 + K_N * 44, UI_POPUP_RETURN_H, on_return, 0));
    radio_audio_use(RADIO_AUDIO_SCOPE, 1);
}

void audio_ui_update(void)
{
    TickType_t now = xTaskGetTickCount();
    char t[40];

    if (!a.root || !m)
        return;
    if (now - a.spec_at >= pdMS_TO_TICKS(SPEC_MS)) {
        a.spec_at = now;
        spectrum();
    }
    if (now - a.scope_at >= pdMS_TO_TICKS(SCOPE_MS)) {
        a.scope_at = now;
        oscilloscope();
    }
    if (now - a.level_at >= pdMS_TO_TICKS(LEVEL_MS)) {
        a.level_at = now;
        level();
    }
    lv_snprintf(t, sizeof t, "%s%s", memory_mode_name(radio.mode),
                radio.squelch_open ? "" : tr(STR_AUDIO_SQUELCH_CLOSED));
    if (strcmp(t, a.status_shown)) {
        strcpy(a.status_shown, t);
        lv_label_set_text(a.status, t);
    }
    for (int k = 0; k < K_N; k++) {
        value_text(k, t, sizeof a.value_shown[k]);
        if (strcmp(t, a.value_shown[k])) {
            strcpy(a.value_shown[k], t);
            lv_label_set_text(a.value[k], t);
            lv_obj_set_style_text_color(a.value[k], ui_c(k == K_NOTCH && radio.notch &&
                                                         radio_func_ok(RADIO_FUNC_NOTCH, radio.mode)
                                                         ? UI_GREEN : UI_FG), 0);
        }
    }
}

void audio_ui_closed(void)
{
    a.root = 0;
    radio_audio_use(RADIO_AUDIO_SCOPE, 0);
    vPortFree(m);                       /* the canvases, gone with the root, no longer draw them */
    m = 0;
}
