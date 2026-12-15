/* The FT8 page: see ft8_ui.h */
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "audio_spec.h"
#include "ft8_rx.h"
#include "ft8_ui.h"
#include "menu_ui.h"
#include "popup.h"
#include "radio.h"
#include "radio_ui.h"
#include "theme.h"

#define ROWS    6
#define KEYS_X  (LV_HOR_RES - 70)
#define BINS    96                      /* 0 to 3 kHz, 31.25 Hz each */
#define BIN_W   4
#define WF_W    (BINS * BIN_W)
#define WF_H    36
#define WF_MS   100                     /* a row this often */
#define RGB565(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))

static uint16_t wf_px[WF_H * WF_W];
static uint16_t palette[256];

/* the FT8 frequencies, one a band (the band keys' ranges pick) */
static const uint32_t ft8_hz[] = {
    1840000, 3573000, 7074000, 10136000, 14074000, 18100000, 21074000,
    24915000, 28074000, 50313000, 144174000,
};

static struct {
    lv_obj_t *root, *time[ROWS], *snr[ROWS], *msg[ROWS], *status, *freq, *mode, *wf;
    uint32_t hz_shown;
    int mode_shown;
    TickType_t wf_at;
    int32_t floor10;                    /* the noise's level, tenths of a dB, 0 not yet */
    void (*exit)(void);
    uint32_t from;                      /* CLEAR: decodes before this not shown */
    uint32_t seq_shown;
    char status_shown[64];
} f;

static uint32_t tuned_hz(void)
{
    return radio_want_hz ? radio_want_hz : radio.hz;
}

static void on_tune(lv_event_t *e)
{
    uint32_t lo, hi, hz = 7074000;      /* outside the bands: 40 m, the busiest at night */
    char t[40];

    (void)e;
    if (radio_ui_band_edges(tuned_hz(), &lo, &hi))
        for (unsigned i = 0; i < sizeof ft8_hz / sizeof ft8_hz[0]; i++)
            if (ft8_hz[i] >= lo && ft8_hz[i] <= hi)
                hz = ft8_hz[i];
    if (!radio_can_tune(hz) || !radio_mode_ok(RADIO_USB, hz))
        return;
    radio_request(hz, RADIO_USB);
    lv_snprintf(t, sizeof t, "FT8: %lu.%03lu MHz USB", (unsigned long)(hz / 1000000),
                (unsigned long)(hz / 1000 % 1000));
    menu_ui_note(t);
}

static void on_clear(lv_event_t *e)
{
    (void)e;
    f.from = ft8_rx_seq();
    f.seq_shown = f.from - 1;           /* draw again */
}

static void on_return(lv_event_t *e)
{
    (void)e;
    if (f.exit)
        f.exit();
}

static lv_obj_t *key(int y, int h, lv_event_cb_t cb)
{
    lv_obj_t *k = ui_box(f.root, KEYS_X, y, 64, h);

    ui_tile_style(k, UI_TILE_NORMAL);
    lv_obj_set_style_bg_color(k, ui_c(0x34445C), LV_STATE_PRESSED);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, 0);
    return k;
}

/* dark blue, blue, cyan, yellow, white */
static void make_palette(void)
{
    static const uint8_t stop[5][3] = { { 0, 0, 24 }, { 0, 40, 170 }, { 0, 200, 220 }, { 250, 220, 0 },
                                        { 255, 255, 255 } };

    for (int i = 0; i < 256; i++) {
        int s = i * 4 / 256, t = i * 4 % 256;
        const uint8_t *a = stop[s], *b = stop[s + 1];

        palette[i] = RGB565(a[0] + (b[0] - a[0]) * t / 256, a[1] + (b[1] - a[1]) * t / 256,
                            a[2] + (b[2] - a[2]) * t / 256);
    }
}

/* a new row on top of the waterfall, the others down one */
static void waterfall_row(void)
{
    static int16_t x[AUDIO_SPEC_N];
    int16_t db[BINS];
    int32_t sum = 0;

    ft8_rx_audio(x, AUDIO_SPEC_N);
    audio_spec(x, db, BINS);
    for (int k = 2; k < BINS; k++)      /* not the lowest two: DC and hum */
        sum += db[k];
    sum /= BINS - 2;                    /* this row's mean: the floor follows it slowly */
    f.floor10 = f.floor10 ? f.floor10 + (sum - f.floor10) / 8 : sum;
    memmove(wf_px + WF_W, wf_px, sizeof wf_px - WF_W * sizeof wf_px[0]);
    for (int k = 0; k < BINS; k++) {
        int v = (db[k] - f.floor10 + 30) * 255 / 300;  /* 3 dB under the floor to 27 over */
        uint16_t c = palette[v < 0 ? 0 : v > 255 ? 255 : v];

        for (int i = 0; i < BIN_W; i++)
            wf_px[k * BIN_W + i] = c;
    }
    lv_obj_invalidate(f.wf);
}

void ft8_ui_build(lv_obj_t *root, int top, void (*exit)(void))
{
    int strip = 26 + WF_H + 14;         /* the frequency, the waterfall, its scale */
    static const char *const scale[4] = { "0", "1 kHz", "2 kHz", "3 kHz" };
    int h = LV_VER_RES - 23 - top - strip, rh = (h - 18) / ROWS, w = KEYS_X - 6;
    lv_obj_t *k, *l;

    memset(&f, 0, sizeof f);
    f.root = root;
    f.exit = exit;
    f.from = ft8_rx_seq();
    f.seq_shown = f.from - 1;
    f.mode_shown = -1;
    if (!palette[255])
        make_palette();
    memset(wf_px, 0, sizeof wf_px);
    f.freq = ui_text(root, &ui_font_bold_18, UI_FG, "");
    lv_obj_align(f.freq, LV_ALIGN_TOP_LEFT, 10, top + 4);
    f.mode = ui_text(root, &ui_font_bold_16, UI_GREEN, "");
    lv_obj_align(f.mode, LV_ALIGN_TOP_LEFT, 110, top + 6);
    f.wf = lv_canvas_create(root);
    lv_canvas_set_buffer(f.wf, wf_px, WF_W, WF_H, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(f.wf, 10, top + 26);
    for (int i = 0; i < 4; i++) {       /* under it, each at its place: 0, 1, 2, 3 kHz */
        int x = 10 + i * WF_W / 3, lw = lv_text_get_width(scale[i], strlen(scale[i]), &ui_font_semi_12, 0);

        l = ui_text(root, &ui_font_semi_12, UI_DIM, scale[i]);
        lv_obj_set_pos(l, i == 0 ? x : i == 3 ? x - lw : x - lw / 2, top + 26 + WF_H);
    }
    top += strip;
    for (int r = 0; r < ROWS; r++) {
        lv_obj_t *b = ui_box(root, 0, top + r * rh, w, rh);

        lv_obj_set_style_border_side(b, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_border_color(b, ui_c(UI_EDGE), 0);
        f.time[r] = ui_text(b, &ui_font_semi_14, UI_DIM, "");
        lv_obj_align(f.time[r], LV_ALIGN_LEFT_MID, 6, 0);
        f.snr[r] = ui_text(b, &ui_font_semi_14, UI_CYAN, "");
        lv_obj_align(f.snr[r], LV_ALIGN_RIGHT_MID, -(w - 84), 0);
        f.msg[r] = ui_text(b, &ui_font_bold_16, UI_FG, "");
        lv_obj_align(f.msg[r], LV_ALIGN_LEFT_MID, 94, 0);
    }
    f.status = ui_text(root, &ui_font_semi_12, UI_DIM, "");
    lv_obj_align(f.status, LV_ALIGN_TOP_LEFT, 8, top + ROWS * rh + 2);
    top -= strip;
    k = key(top + 2, 44, on_tune);
    lv_obj_center(ui_text(k, &ui_font_bold_16, UI_FG, "TUNE"));
    k = key(top + 52, 44, on_clear);
    lv_obj_center(ui_text(k, &ui_font_bold_16, UI_FG, "CLEAR"));
    k = key(top + 172, UI_POPUP_RETURN_H, on_return);
    ui_return_icon(k);
    ft8_rx_on(1);
}

static void status_text(char *t, int size)
{
    struct ft8_rx_status s;
    char last[32] = "";

    ft8_rx_status(&s);
    if (s.last_n >= 0)
        lv_snprintf(last, sizeof last, ", last %d in %lu.%lu s", s.last_n,
                    (unsigned long)(s.last_ms / 1000), (unsigned long)(s.last_ms / 100 % 10));
    if (radio.mode != RADIO_USB && radio.mode != RADIO_LSB)
        lv_snprintf(t, size, "FT8 is USB: press TUNE");
    else if (!radio.squelch_open)
        lv_snprintf(t, size, "The squelch is closed: SQL down to 0");
    else if (s.state == FT8_RX_NO_TIME)
        lv_snprintf(t, size, "No UTC time: the GPS on, with a fix");
    else if (s.state == FT8_RX_WAITING)
        lv_snprintf(t, size, "Waiting for the next slot%s", last);
    else if (s.state == FT8_RX_DECODING)
        lv_snprintf(t, size, "Decoding %02lu:%02lu%s", (unsigned long)(s.slot_s / 60 % 60),
                    (unsigned long)(s.slot_s % 60), last);
    else
        lv_snprintf(t, size, "Listening %02lu:%02lu%s", (unsigned long)(s.slot_s / 60 % 60),
                    (unsigned long)(s.slot_s % 60), last);
}

void ft8_ui_update(void)
{
    char t[64];
    uint32_t seq;

    if (!f.root)
        return;
    if (tuned_hz() != f.hz_shown) {
        uint32_t hz = f.hz_shown = tuned_hz();

        lv_snprintf(t, sizeof t, "%lu.%03lu.%02lu", (unsigned long)(hz / 1000000),
                    (unsigned long)(hz / 1000 % 1000), (unsigned long)(hz % 1000 / 10));
        lv_label_set_text(f.freq, t);
    }
    if (radio.mode != f.mode_shown) {
        f.mode_shown = radio.mode;
        lv_label_set_text(f.mode, radio.mode == RADIO_USB ? "USB" : radio.mode == RADIO_LSB ? "LSB" : "");
    }
    if (xTaskGetTickCount() - f.wf_at >= pdMS_TO_TICKS(WF_MS)) {
        f.wf_at = xTaskGetTickCount();
        waterfall_row();
    }
    status_text(t, sizeof t);
    if (strcmp(t, f.status_shown)) {
        strcpy(f.status_shown, t);
        lv_label_set_text(f.status, t);
    }
    seq = ft8_rx_seq();
    if (seq == f.seq_shown)
        return;
    f.seq_shown = seq;
    for (int r = 0; r < ROWS; r++) {    /* the newest first */
        struct ft8_line l;
        uint32_t i = seq - 1 - (uint32_t)r;

        if (seq < (uint32_t)r + 1 || i < f.from || ft8_rx_line(i, &l)) {
            lv_label_set_text(f.time[r], "");
            lv_label_set_text(f.snr[r], "");
            lv_label_set_text(f.msg[r], "");
            continue;
        }
        lv_snprintf(t, sizeof t, "%02lu:%02lu", (unsigned long)(l.slot_s / 60 % 60),
                    (unsigned long)(l.slot_s % 60));
        lv_label_set_text(f.time[r], t);
        lv_snprintf(t, sizeof t, "%+d", l.snr_db);
        lv_label_set_text(f.snr[r], t);
        lv_label_set_text(f.msg[r], l.text);
        lv_obj_set_style_text_color(f.msg[r], ui_c(!strncmp(l.text, "CQ ", 3) ? UI_GREEN : UI_FG), 0);
    }
}

void ft8_ui_closed(void)
{
    f.root = 0;
    ft8_rx_on(0);
}
