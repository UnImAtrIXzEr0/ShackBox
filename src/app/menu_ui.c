/* The MENU and QUICK MENU pages: see menu_ui.h.
 *
 * Laid out as the stock screens (the MENU grid of 2 x 5 tiles with the
 * page numbers and a return key under it; the lists with four rows and the
 * up / down / return column at the right), drawn in this firmware's own
 * look (theme.h). The tiles' pictures are ours: a few lines each. */
#include "FreeRTOS.h"
#include "task.h"
#include "apo.h"
#include "call_ui.h"
#include "dials.h"
#include "gps.h"
#include "gps_ui.h"
#include "radio.h"
#include "refcal_ui.h"
#include "wifi_ui.h"
#include "battery_ui.h"
#include "bt_ui.h"
#include "cw_ui.h"
#include "rtty_ui.h"
#include "aprs_ui.h"
#include "wspr_ui.h"
#include "bbs_ui.h"
#include "hell_ui.h"
#include "sstv_ui.h"
#include "dmm_ui.h"
#include "home_ui.h"
#include "others_ui.h"
#include "display_ui.h"
#include "sdcard_ui.h"
#include "memory_ui.h"
#include "mpad_ui.h"
#include "pic_ui.h"
#include "scan_ui.h"
#include "ft8_ui.h"
#include "meter_ui.h"
#include "swr_ui.h"
#include "log_ui.h"
#include "station_ui.h"
#include "conn_ui.h"
#include "tone_ui.h"
#include "audio_ui.h"
#include "rec_ui.h"
#include "dvmode_ui.h"
#include "cs_ui.h"
#include "dvmem_ui.h"
#include "dv_set_ui.h"
#include "dv_rpt_ui.h"
#include "dv_reply_ui.h"
#include "dtmf_ui.h"
#include "hotspot_ui.h"
#include "world_ui.h"
#include "keys.h"
#include "menu_ui.h"
#include "entry.h"
#include "popup.h"
#include "settings.h"
#include "theme.h"
#include "timeset.h"
#include "tx_guard.h"
#define LOG_TAG "menu"
#include "log.h"

#define TOP      23                     /* under the status bar */
#define BAR_H    22                     /* the title bar */
#define NOTE_MS  1500

/* ------------------------------------------------------------ the tiles' pictures */

enum icon {
    I_SCOPE, I_AUDIO, I_VOICE, I_METER, I_SWR, I_MEMORY, I_SCAN, I_MPAD, I_RECORD, I_SET,
    I_DVMEM, I_CS, I_CD, I_REPLY, I_GW, I_PICTURE, I_GPS, I_DTMF, I_PRESET,
};

static lv_layer_t *ilayer;
static int ix, iy;                      /* the picture's top left (it is 40 x 30) */
static lv_color_t icol;

static void ln(int x1, int y1, int x2, int y2, int w)
{
    lv_draw_line_dsc_t d;

    lv_draw_line_dsc_init(&d);
    d.color = icol;
    d.width = w;
    d.round_start = d.round_end = 1;
    d.p1.x = ix + x1;
    d.p1.y = iy + y1;
    d.p2.x = ix + x2;
    d.p2.y = iy + y2;
    lv_draw_line(ilayer, &d);
}

/* a rectangle's outline (@fill: filled), corners @r */
static void rect(int x, int y, int w, int h, int r, int fill)
{
    lv_draw_rect_dsc_t d;
    lv_area_t a = { ix + x, iy + y, ix + x + w - 1, iy + y + h - 1 };

    lv_draw_rect_dsc_init(&d);
    d.radius = r;
    d.bg_opa = fill ? LV_OPA_COVER : LV_OPA_TRANSP;
    d.bg_color = icol;
    d.border_width = fill ? 0 : 2;
    d.border_color = icol;
    lv_draw_rect(ilayer, &d, &a);
}

static void arc(int cx, int cy, int r, int a0, int a1, int w)
{
    lv_draw_arc_dsc_t d;

    lv_draw_arc_dsc_init(&d);
    d.color = icol;
    d.width = w;
    d.center.x = ix + cx;
    d.center.y = iy + cy;
    d.radius = r;
    d.start_angle = a0;                 /* degrees, clockwise from 3 o'clock */
    d.end_angle = a1;
    d.rounded = 1;
    lv_draw_arc(ilayer, &d);
}

static void text(int x, int y, const char *t)
{
    lv_draw_label_dsc_t d;
    lv_area_t a = { ix + x, iy + y, ix + 40, iy + y + 18 };

    lv_draw_label_dsc_init(&d);
    d.color = icol;
    d.font = &ui_font_bold_16;
    d.text = t;
    lv_draw_label(ilayer, &d, &a);
}

static void draw_icon(enum icon ic)
{
    switch (ic) {
    case I_SCOPE:                       /* a spectrum's bars */
        for (int i = 0; i < 8; i++) {
            static const int hh[] = { 6, 10, 8, 22, 28, 14, 9, 5 };

            rect(2 + i * 5, 30 - hh[i], 3, hh[i], 0, 1);
        }
        ln(0, 30, 40, 30, 1);
        break;
    case I_AUDIO:                       /* a waveform */
        for (int i = 0; i < 8; i++) {
            static const int a[] = { 4, 10, 6, 13, 9, 12, 5, 3 };

            ln(2 + i * 5, 15 - a[i], 2 + i * 5, 15 + a[i], 2);
        }
        break;
    case I_VOICE:                       /* a microphone */
        rect(14, 0, 12, 20, 6, 0);
        arc(20, 14, 11, 0, 180, 2);
        ln(20, 25, 20, 30, 2);
        ln(13, 30, 27, 30, 2);
        break;
    case I_METER:                       /* three bars */
        for (int i = 0; i < 3; i++) {
            rect(2, 3 + i * 10, 36, 6, 1, 0);
            rect(2, 3 + i * 10, 10 + i * 8, 6, 1, 1);
        }
        break;
    case I_SWR:                         /* a dip */
        ln(2, 2, 2, 30, 1);
        ln(2, 30, 38, 30, 1);
        ln(4, 4, 14, 14, 2);
        ln(14, 14, 20, 26, 2);
        ln(20, 26, 26, 14, 2);
        ln(26, 14, 37, 4, 2);
        break;
    case I_MEMORY:                      /* a book */
        rect(8, 0, 24, 30, 2, 0);
        for (int y = 7; y < 28; y += 6)
            ln(13, y, 27, y, 2);
        break;
    case I_SCAN:                        /* round arrows */
        arc(20, 15, 12, 200, 340, 3);
        arc(20, 15, 12, 20, 160, 3);
        ln(31, 9, 33, 2, 3);
        ln(9, 21, 7, 28, 3);
        break;
    case I_MPAD:                        /* a note */
        rect(8, 0, 24, 30, 2, 0);
        ln(13, 8, 27, 8, 2);
        ln(13, 15, 27, 15, 2);
        ln(13, 22, 21, 22, 2);
        break;
    case I_RECORD:                      /* a cassette */
        rect(2, 4, 36, 24, 3, 0);
        arc(13, 15, 5, 0, 360, 2);
        arc(27, 15, 5, 0, 360, 2);
        break;
    case I_SET:                         /* a cog */
        arc(20, 15, 9, 0, 360, 4);
        for (int i = 0; i < 4; i++) {
            static const int dx[] = { 0, 13, 9, -9 }, dy[] = { -13, 0, 9, 9 };

            ln(20 + dx[i] * 10 / 13, 15 + dy[i] * 10 / 13, 20 + dx[i], 15 + dy[i], 4);
            ln(20 - dx[i] * 10 / 13, 15 - dy[i] * 10 / 13, 20 - dx[i], 15 - dy[i], 4);
        }
        break;
    case I_DVMEM:
        rect(6, 0, 28, 30, 2, 0);
        text(10, 6, "DV");
        break;
    case I_CS:
        text(9, 6, "CS");
        rect(4, 2, 32, 26, 4, 0);
        break;
    case I_CD:                          /* a list of calls */
        for (int i = 0; i < 4; i++) {
            rect(2, 2 + i * 7, 4, 4, 1, 1);
            ln(10, 4 + i * 7, 38, 4 + i * 7, 2);
        }
        break;
    case I_REPLY:                       /* a reply arrow */
        arc(22, 18, 10, 180, 360, 3);
        ln(32, 18, 32, 28, 3);
        ln(12, 18, 6, 12, 3);
        ln(12, 18, 18, 12, 3);
        break;
    case I_GW:                          /* a cloud */
        arc(14, 20, 8, 90, 270, 3);
        arc(22, 13, 9, 180, 360, 3);
        arc(28, 20, 8, 270, 90, 3);
        ln(14, 28, 28, 28, 3);
        break;
    case I_PICTURE:                     /* a frame and a hill */
        rect(2, 2, 36, 26, 2, 0);
        ln(6, 24, 16, 12, 2);
        ln(16, 12, 24, 20, 2);
        ln(24, 20, 28, 16, 2);
        ln(28, 16, 34, 24, 2);
        break;
    case I_GPS:                         /* a target */
        arc(20, 15, 11, 0, 360, 2);
        arc(20, 15, 4, 0, 360, 4);
        ln(20, 0, 20, 6, 2);
        ln(20, 24, 20, 30, 2);
        ln(5, 15, 11, 15, 2);
        ln(29, 15, 35, 15, 2);
        break;
    case I_DTMF:                        /* a keypad */
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 3; c++)
                rect(9 + c * 8, 1 + r * 7, 6, 5, 1, 1);
        break;
    case I_PRESET:                      /* stacked cards */
        rect(10, 0, 26, 18, 2, 0);
        rect(6, 6, 26, 18, 2, 0);
        rect(2, 12, 26, 18, 2, 1);
        break;
    }
}

static void on_icon_draw(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target(e);
    lv_area_t a;
    int ic = (int)(intptr_t)lv_event_get_user_data(e);

    lv_obj_get_coords(o, &a);
    ilayer = lv_event_get_layer(e);
    ix = a.x1 + (lv_area_get_width(&a) - 40) / 2;
    iy = a.y1 + 10;
    icol = ui_c(lv_obj_has_flag(o, LV_OBJ_FLAG_USER_1) ? UI_FAINT : UI_CYAN);
    draw_icon((enum icon)ic);
}

/* ------------------------------------------------------------ what the pages hold */

enum act { A_NONE, A_SCOPE, A_SET, A_HISTORY, A_GPS, A_MEMORY, A_SCAN, A_FT8, A_METER, A_SWR, A_DIGI, A_MPAD, A_AUDIO, A_RECORD, A_CS, A_DVMEM, A_REPLY, A_DTMF, A_PICTURE, A_HOTSPOT,
           A_MYST };

struct tile_def {
    const char *name;
    enum icon icon;
    enum act act;
};

static const struct tile_def menu_tiles[2][10] = {
    { { "SCOPE", I_SCOPE, A_SCOPE }, { "AUDIO", I_AUDIO, A_AUDIO }, { "VOICE", I_VOICE, A_NONE },
      { "METER", I_METER, A_METER }, { "SWR", I_SWR, A_SWR }, { "MEMORY", I_MEMORY, A_MEMORY },
      { "SCAN", I_SCAN, A_SCAN }, { "MPAD", I_MPAD, A_MPAD }, { "RECORD", I_RECORD, A_RECORD },
      { "SET", I_SET, A_SET } },
    { { "DV MEMORY", I_DVMEM, A_DVMEM }, { "CS", I_CS, A_CS }, { "CD", I_CD, A_HISTORY },
      { "DV A-RPLY", I_REPLY, A_REPLY }, { "DV GW", I_GW, A_HOTSPOT }, { "PICTURE", I_PICTURE, A_PICTURE },
      { "GPS", I_GPS, A_GPS }, { "DTMF", I_DTMF, A_DTMF }, { "DIGITAL", I_PRESET, A_DIGI },
      { "SET", I_SET, A_SET } },
};

/* stock's SET groups, in its order; of their settings only Function's
 * (P_FUNC, P_REF), Time Set's (P_TIME) and the groups in set_page[] are
 * here yet, each with stock's other items greyed; Battery (P_BATT) is ours */
static const char *const set_groups[] = {
    "Tone Control/TBW", "Function", "My Station", "DV Set", "DV Repeater Monitor Set",
    "QSO/RX Log", "Connectors", "Display", "Time Set", "Bluetooth Set", "WLAN Set", "SD Card", "Others",
    "Battery",                          /* not stock's: charging while on, what the charger measures */
    "DV Modes",                         /* not stock's: DMR, YSF, P25, NXDN, M17 (P_DVM) */
    /* not stock's: upstream's "My Station" (the DV modes' call sign and
     * IDs, P_MYST); stock's "My Station" above is ours (P_STATION) */
    "DV My Station",
};
#define N_SET ((int)(sizeof set_groups / sizeof set_groups[0]))

#define SET_FUNC 1                      /* "Function": its page (P_FUNC) */
#define SET_DVM 14                      /* "DV Modes": its list (P_DVM), a page a mode (P_DVMODE) */
#define SET_MYST 15                     /* "DV My Station": its list (P_MYST) */
#define SET_TIME 8                      /* "Time Set": its page (P_TIME) */
#define SET_WLAN 10                     /* "WLAN Set": its page (P_WLAN, wifi_ui.c) */
#define SET_BATT 13                     /* "Battery": its page (P_BATT, battery_ui.c) */
#define SET_BT 9                       /* "Bluetooth Set": its page (P_BT, bt_ui.c) */
#define SET_OTHERS 12                   /* "Others": its page (P_OTHERS, others_ui.c) */
#define SET_DISP 7                      /* "Display": its page (P_DISP, display_ui.c) */
#define SET_SD 11                       /* "SD Card": its page (P_SD, sdcard_ui.c) */
#define SET_LOG 5                       /* "QSO/RX Log": its page (P_LOG, log_ui.c) */
#define SET_STATION 2                   /* "My Station": its page (P_STATION, station_ui.c) */
#define SET_CONN 6                      /* "Connectors": its page (P_CONN, conn_ui.c) */
#define SET_TONE 0                      /* "Tone Control/TBW": its page (P_TONE, tone_ui.c) */
#define SET_DVSET 3                     /* "DV Set": its page (P_DVSET, dv_set_ui.c) */
#define SET_DVRPT 4                     /* "DV Repeater Monitor Set": its page (P_DVRPT, dv_rpt_ui.c) */

/* FUNCTION's rows */
enum { F_REF, F_AUTO_TS, F_APO, F_BEEP, F_CAPTURE, F_PTT_LOCK, F_TOT, F_TXPROT, F_RDS, F_FT8_BG, F_N };
/* stock's rows this firmware has nothing behind yet: greyed */
static const char *const func_not_yet[] = {
    [F_BEEP] = "Beep Level",            /* no beep sound is made */
    [F_CAPTURE] = "Screen Capture",     /* the console's screenshots only */
};

/* TIME SET's rows: the offset, then what the clock is now (the GPS's
 * time: no clock chip of its own; timeset.h) */
enum { T_OFFSET, T_DATE, T_UTC, T_LOCAL, T_SYNC, T_NTP, T_N };

/* the QUICK MENU's items */
enum { Q_HISTORY, Q_CALL, Q_N };

/* ------------------------------------------------------------ the pages */

enum page { P_NONE, P_MENU1, P_MENU2, P_SET, P_QUICK, P_GPS, P_TIME, P_FUNC, P_REF, P_WLAN, P_BATT,
            P_MEM, P_SCAN, P_FT8, P_BT, P_OTHERS, P_DISP, P_METER, P_SWR, P_SD, P_DIGI, P_CW, P_RTTY, P_APRS, P_MPAD, P_LOG, P_STATION, P_TONE, P_CONN, P_AUDIO, P_REC,
            P_DVM, P_DVMODE, P_CS, P_DVMEM, P_DVSET, P_DVRPT, P_REPLY, P_DTMF, P_PIC, P_HOTSPOT, P_BBS, P_HELL, P_SSTV, P_HOME, P_WSPR,
            P_MYST, P_WORLD, P_DMM };
/* the pages that are lists */
#define IS_LIST(p) ((p) == P_SET || (p) == P_QUICK || (p) == P_TIME || (p) == P_FUNC || (p) == P_DIGI \
                    || (p) == P_DVM || (p) == P_MYST)

/* MENU > DIGITAL: the digital modes, each its page (P_NONE: not here yet) */
static const struct { const char *name, *what; enum page page; } digi_modes[] = {
    { "FT8", "receive; send locked", P_FT8 },
    { "CW", "decoder", P_CW },
    { "RTTY", "decoder", P_RTTY },
    { "WSPR", "receive, 2 min slots", P_WSPR },
    { "APRS", "receive, 144.390", P_APRS },
    { "BBS", "monitor, mail; TX locked", P_BBS },
    { "HELL", "Feld Hell receive", P_HELL },
    { "SSTV", "Martin receive; send locked", P_SSTV },
    { "HOME", "DTMF to Wi-Fi; receive only", P_HOME },
    { "CLOCK", "world map, gray line, heard", P_WORLD },
    { "DMM", "multimeter via Wi-Fi bridge", P_DMM },
};
#define N_DIGI ((int)(sizeof digi_modes / sizeof digi_modes[0]))

/* the SET groups that open a page of their own: their EXIT is back to SET */
static const struct { int group; enum page page; } set_pages[] = {
    { SET_WLAN, P_WLAN }, { SET_BATT, P_BATT }, { SET_BT, P_BT }, { SET_OTHERS, P_OTHERS }, { SET_DISP, P_DISP }, { SET_SD, P_SD },
    { SET_LOG, P_LOG }, { SET_STATION, P_STATION },
    { SET_CONN, P_CONN },
    { SET_TONE, P_TONE },
    { SET_DVSET, P_DVSET },
    { SET_DVRPT, P_DVRPT },
};

static enum page set_page(int group)
{
    for (unsigned i = 0; i < sizeof set_pages / sizeof set_pages[0]; i++)
        if (set_pages[i].group == group)
            return set_pages[i].page;
    return P_NONE;
}

static int is_set_page(enum page p)
{
    for (unsigned i = 0; i < sizeof set_pages / sizeof set_pages[0]; i++)
        if (set_pages[i].page == p && p != P_WLAN)
            return 1;
    return 0;
}
#define ROWS 4

static struct {
    enum page at, want;                 /* the page open; the one asked for (P_NONE + close) */
    int close;                          /* asked to close */
    lv_obj_t *root, *page_no;
    int sel, top;                       /* a list's choice and first row shown */
    int dv;                             /* the radio in a digital voice mode */
    int n;                              /* a list's items */
    lv_obj_t *row[ROWS], *row_text[ROWS], *row_value[ROWS], *thumb;
    int list_x;                         /* a list's left edge */
    int edit;                           /* TIME SET: the value being changed by the MAIN dial */
    int dv_mode;                        /* DV MODES: the mode whose page is open (DVMODE_*) */
} pg;

static lv_obj_t *note;
static TickType_t note_at;

void menu_ui_note(const char *t)
{
    if (note)
        lv_obj_delete(note);
    note = ui_box(lv_layer_top(), 0, 0, 260, 44);
    ui_panel_style(note, 8, UI_PANEL, UI_PANEL_HI, UI_CYAN);
    lv_obj_t *l = ui_text(note, &ui_font_bold_16, UI_FG, t);
    lv_obj_center(l);
    lv_obj_align(note, LV_ALIGN_CENTER, 0, 0);
    note_at = xTaskGetTickCount();
}

static void want(enum page p)
{
    pg.want = p;
}

static void close_all(void)
{
    pg.close = 1;
}

static void act(enum act a, const char *name)
{
    char t[40];

    switch (a) {
    case A_SCOPE: close_all(); break;   /* the scope is on the main screen */
    case A_SET: pg.sel = pg.top = 0; want(P_SET); break;
    case A_HISTORY: close_all(); call_ui_history_open(); break;
    case A_GPS: want(P_GPS); break;
    case A_MEMORY: want(P_MEM); break;
    case A_SCAN: want(P_SCAN); break;
    case A_FT8: want(P_FT8); break;
    case A_DIGI: pg.sel = pg.top = 0; want(P_DIGI); break;
    case A_METER: want(P_METER); break;
    case A_SWR: want(P_SWR); break;
    case A_MPAD: want(P_MPAD); break;
    case A_AUDIO: want(P_AUDIO); break;
    case A_RECORD: want(P_REC); break;
    case A_CS: want(P_CS); break;
    case A_DVMEM: want(P_DVMEM); break;
    case A_REPLY: want(P_REPLY); break;
    case A_DTMF: want(P_DTMF); break;
    case A_PICTURE: want(P_PIC); break;
    case A_HOTSPOT: want(P_HOTSPOT); break;
    case A_MYST: pg.sel = pg.top = 0; want(P_MYST); break;
    default:
        lv_snprintf(t, sizeof t, "%s: not yet", name);
        menu_ui_note(t);
        break;
    }
}

static void on_tile(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    const struct tile_def *d = &menu_tiles[pg.at == P_MENU2][i];

    act(d->act, d->name);
}

static void on_page_no(lv_event_t *e)
{
    want((int)(intptr_t)lv_event_get_user_data(e) ? P_MENU2 : P_MENU1);
}

/* DV MODES back to SET, on its row */
static void dvm_exit_to_set(void)
{
    pg.sel = SET_DVM;
    pg.top = SET_DVM / ROWS * ROWS;
    want(P_SET);
}

static void on_return(lv_event_t *e)
{
    (void)e;
    if (pg.at == P_TIME || pg.at == P_FUNC || pg.at == P_MYST)
        want(P_SET);
    else if (pg.at == P_DVM)
        dvm_exit_to_set();
    else if (pg.at == P_SET)
        want(P_MENU1);
    else if (pg.at == P_DIGI)
        want(P_MENU2);
    else
        close_all();
}

/* everything under the status bar, with a title bar */
static lv_obj_t *frame(int x, const char *title)
{
    lv_obj_t *root = ui_box(lv_layer_top(), x, TOP, LV_HOR_RES - x, LV_VER_RES - TOP), *bar, *l;

    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(root, ui_c(UI_BG0), 0);
    lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);       /* touches stop here */
    if (x)
        lv_obj_set_style_border_side(root, LV_BORDER_SIDE_LEFT, 0);
    lv_obj_set_style_border_width(root, x ? 1 : 0, 0);
    lv_obj_set_style_border_color(root, ui_c(UI_CYAN), 0);
    bar = ui_box(root, 0, 0, LV_HOR_RES - x, BAR_H);
    ui_panel_style(bar, 0, UI_PANEL, UI_PANEL_HI, UI_EDGE);
    l = ui_text(bar, &ui_font_bold_16, UI_FG, title);
    lv_obj_align(l, LV_ALIGN_CENTER, 0, 0);
    pg.page_no = ui_text(bar, &ui_font_semi_14, UI_FG, "");
    lv_obj_align(pg.page_no, LV_ALIGN_RIGHT_MID, -10, 0);
    return root;
}

/* a key with the popups' look, @cb on a touch */
static lv_obj_t *key(lv_obj_t *parent, int x, int y, int w, int h, lv_event_cb_t cb, void *arg)
{
    lv_obj_t *k = ui_box(parent, x, y, w, h);

    ui_tile_style(k, UI_TILE_NORMAL);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, arg);
    return k;
}

/* the GPS page's EXIT: back to the MENU page it came from */
static void gps_exit(void)
{
    want(P_MENU2);
}

/* a digital mode's page's return: back to the DIGITAL list */
static void digi_exit(void)
{
    want(P_DIGI);
}

static void build_gps(void)
{
    pg.root = frame(0, "GPS");
    gps_ui_build(pg.root, BAR_H, gps_exit);
}

/* the REF ADJUST page's return: back to FUNCTION */
static void ref_exit(void)
{
    want(P_FUNC);
}

static void build_ref(void)
{
    pg.root = frame(0, "REF ADJUST");
    refcal_ui_build(pg.root, BAR_H, ref_exit);
}

/* the WLAN SET page's return: back to SET */
static void wlan_exit(void)
{
    want(P_SET);
}

static void build_wlan(void)
{
    pg.root = frame(0, "WLAN SET");
    wifi_ui_build(pg.root, BAR_H, wlan_exit);
}

/* MEMORY's return: back to the MENU page; a channel tuned to: closed */
static void mem_exit(void)
{
    want(P_MENU1);
}

static void build_mem(void)
{
    pg.root = frame(0, "MEMORY");
    memory_ui_build(pg.root, BAR_H, mem_exit, close_all);
}

static void build_scan(void)
{
    pg.root = frame(0, "SCAN");
    scan_ui_build(pg.root, BAR_H, mem_exit, close_all);        /* back to MENU, as MEMORY */
}

static void build_mpad(void)
{
    pg.root = frame(0, "MPAD");
    mpad_ui_build(pg.root, BAR_H, mem_exit, close_all);        /* back to MENU, as MEMORY */
}

static void build_meter(void)
{
    pg.root = frame(0, "METER");
    meter_ui_build(pg.root, BAR_H, mem_exit);           /* back to MENU, as MEMORY */
}

static void build_swr(void)
{
    pg.root = frame(0, "SWR");
    swr_ui_build(pg.root, BAR_H, mem_exit);             /* back to MENU, as MEMORY */
}

static void build_cw(void)
{
    pg.root = frame(0, "CW");
    cw_ui_build(pg.root, BAR_H, digi_exit);
}

static void build_rtty(void)
{
    pg.root = frame(0, "RTTY");
    rtty_ui_build(pg.root, BAR_H, digi_exit);
}

static void build_aprs(void)
{
    pg.root = frame(0, "APRS");
    aprs_ui_build(pg.root, BAR_H, digi_exit);
}

static void build_wspr(void)
{
    pg.root = frame(0, "WSPR");
    wspr_ui_build(pg.root, BAR_H, digi_exit);   /* back to the DIGITAL list */
}

static void build_bbs(void)
{
    pg.root = frame(0, "BBS");
    bbs_ui_build(pg.root, BAR_H, digi_exit);
}

static void build_hell(void)
{
    pg.root = frame(0, "HELL");
    hell_ui_build(pg.root, BAR_H, digi_exit);
}

static void build_sstv(void)
{
    pg.root = frame(0, "SSTV");
    sstv_ui_build(pg.root, BAR_H, digi_exit);
}

static void build_home(void)
{
    pg.root = frame(0, "HOME");
    home_ui_build(pg.root, BAR_H, digi_exit);
}

/* MENU > DIGITAL > DMM: a Bluetooth multimeter through a Wi-Fi bridge */
static void build_dmm(void)
{
    pg.root = frame(0, "DMM");
    dmm_ui_build(pg.root, BAR_H, digi_exit);
}

/* MENU > DIGITAL > CLOCK: the world map; its return (and EXIT): the radio's screen */
static void build_world(void)
{
    pg.root = frame(0, "CLOCK");
    world_ui_build(pg.root, BAR_H, close_all);
}

static void build_audio(void)
{
    pg.root = frame(0, "AUDIO");
    audio_ui_build(pg.root, BAR_H, mem_exit);           /* back to MENU, as MEMORY */
}

static void build_rec(void)
{
    pg.root = frame(0, "RECORD");
    rec_ui_build(pg.root, BAR_H, mem_exit);             /* back to MENU, as MEMORY */
}

static void build_cs(void)
{
    pg.root = frame(0, "CS");
    cs_ui_build(pg.root, BAR_H, gps_exit);              /* back to MENU page 2, as GPS */
}

static void build_dvmem(void)
{
    pg.root = frame(0, "DV MEMORY");
    dvmem_ui_build(pg.root, BAR_H, gps_exit, close_all);       /* back to MENU page 2; used: closed */
}

static void build_pic(void)
{
    pg.root = frame(0, "PICTURE");
    pic_ui_build(pg.root, BAR_H, gps_exit);              /* back to MENU page 2, as GPS */
}

/* MENU > DV GW: the receive-only hotspot; its return: back to MENU's second page */
static void build_hotspot(void)
{
    pg.root = frame(0, "HOTSPOT");
    hotspot_ui_build(pg.root, BAR_H, gps_exit);
}

static void build_ft8(void)
{
    pg.root = frame(0, "FT8");
    ft8_ui_build(pg.root, BAR_H, digi_exit);    /* back to the DIGITAL list */
}

static void build_bt(void)
{
    pg.root = frame(0, "BLUETOOTH SET");
    bt_ui_build(pg.root, BAR_H, wlan_exit);             /* its return: back to SET */
}

static void build_others(void)
{
    pg.root = frame(0, "OTHERS");
    others_ui_build(pg.root, BAR_H, wlan_exit);         /* its return: back to SET */
}

static void build_disp(void)
{
    pg.root = frame(0, "DISPLAY");
    display_ui_build(pg.root, BAR_H, wlan_exit);        /* its return: back to SET */
}

static void build_sd(void)
{
    pg.root = frame(0, "SD CARD");
    sdcard_ui_build(pg.root, BAR_H, wlan_exit);         /* its return: back to SET */
}

/* QSO/RX Log's VIEW: the RX HISTORY, the menu closed (as the CD tile) */
static void log_view(void)
{
    close_all();
    call_ui_history_open();
}

static void build_log(void)
{
    pg.root = frame(0, "QSO/RX LOG");
    log_ui_build(pg.root, BAR_H, wlan_exit, log_view);  /* its return: back to SET */
}

static void build_station(void)
{
    pg.root = frame(0, "MY STATION");
    station_ui_build(pg.root, BAR_H, wlan_exit);        /* its return: back to SET */
}

static void build_tone(void)
{
    pg.root = frame(0, "TONE CONTROL/TBW");
    tone_ui_build(pg.root, BAR_H, wlan_exit);           /* its return: back to SET */
}

static void build_conn(void)
{
    pg.root = frame(0, "CONNECTORS");
    conn_ui_build(pg.root, BAR_H, wlan_exit);           /* its return: back to SET */
}

/* a DV mode's page's return: back to the DV MODES list, on its row */
static void dvmode_exit(void)
{
    pg.sel = pg.dv_mode;
    pg.top = pg.dv_mode / ROWS * ROWS;
    want(P_DVM);
}

static void build_dvmode(void)
{
    pg.root = frame(0, dvmode_ui_name(pg.dv_mode));
    dvmode_ui_build(pg.root, BAR_H, pg.dv_mode, dvmode_exit);
}

static void build_dvset(void)
{
    pg.root = frame(0, "DV SET");
    dv_set_ui_build(pg.root, BAR_H, wlan_exit);         /* its return: back to SET */
}

static void build_dvrpt(void)
{
    pg.root = frame(0, "DV REPEATER MONITOR");
    dv_rpt_ui_build(pg.root, BAR_H, wlan_exit);         /* its return: back to SET */
}

static void build_reply(void)
{
    pg.root = frame(0, "DV AUTO REPLY");
    dv_reply_ui_build(pg.root, BAR_H, gps_exit);        /* back to MENU page 2, as GPS */
}

static void build_dtmf(void)
{
    pg.root = frame(0, "DTMF");
    dtmf_ui_build(pg.root, BAR_H, gps_exit);            /* back to MENU page 2, as GPS */
}

static void build_batt(void)
{
    pg.root = frame(0, "BATTERY");
    battery_ui_build(pg.root, BAR_H, wlan_exit);       /* its return: back to SET too */
}

static void build_menu(int second)
{
    pg.root = frame(0, "MENU");
    for (int i = 0; i < 10; i++) {
        const struct tile_def *d = &menu_tiles[second][i];
        lv_obj_t *t = key(pg.root, 6 + (i % 5) * 94, BAR_H + 6 + (i / 5) * 88, 88, 82, on_tile,
                          (void *)(intptr_t)i), *l;

        if (d->act == A_NONE) {         /* not there yet: dim, as stock's DTMF without a mic */
            ui_tile_style(t, UI_TILE_OFF);
            lv_obj_add_flag(t, LV_OBJ_FLAG_USER_1);
        }
        lv_obj_add_event_cb(t, on_icon_draw, LV_EVENT_DRAW_MAIN_END, (void *)(intptr_t)d->icon);
        l = ui_text(t, lv_strlen(d->name) > 7 ? &ui_font_semi_14 : &ui_font_bold_16,
                    d->act == A_NONE ? UI_FAINT : UI_FG, d->name);     /* "DV A-RPLY" fits */
        lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -6);
    }
    /* the page numbers, a touch each, and the return key */
    for (int p = 0; p < 2; p++) {
        lv_obj_t *c = ui_box(pg.root, 170 + p * 100, 210, 34, 34), *l;

        lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(c, ui_c(p == second ? UI_FG : UI_FAINT), 0);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(c, 12);
        lv_obj_add_event_cb(c, on_page_no, LV_EVENT_CLICKED, (void *)(intptr_t)p);
        l = ui_text(c, &ui_font_bold_18, p == second ? UI_BG0 : UI_DIM, p ? "2" : "1");
        lv_obj_center(l);
    }
    ui_return_icon(key(pg.root, LV_HOR_RES - 10 - UI_POPUP_RETURN_W, 210, UI_POPUP_RETURN_W,
                       UI_POPUP_RETURN_H, on_return, 0));
}

/* ---- the lists (SET, QUICK MENU): four rows, the up / down / return column */

static void list_move(int by)
{
    pg.edit = 0;                        /* TIME SET: off the offset, it stops */
    pg.sel += by;
    if (pg.sel >= pg.n)
        pg.sel = pg.n - 1;
    if (pg.sel < 0)
        pg.sel = 0;
    /* a page of four at a time, as stock */
    pg.top = pg.sel / ROWS * ROWS;
}

static const char *quick_name(int i)
{
    return i == Q_HISTORY ? "RX History" : "Call Display";
}

/* FUNCTION's row @i: its name, its value into @t; 1 when it is greyed */
static int func_row(int i, const char **name, char *t, int size)
{
    struct settings s;

    settings_get(&s);
    switch (i) {
    case F_REF:
        *name = "REF Adjust";           /* the reference's trim */
        lv_snprintf(t, size, "%03X", radio_ref);
        return 0;
    case F_AUTO_TS:                     /* TS off: ten times faster turned fast (radio_ui.c) */
        *name = "MAIN Dial Auto TS";
        lv_snprintf(t, size, "%s", s.dial_fast_off ? "OFF" : "ON");
        return 0;
    case F_APO:                         /* no input that long: off, as the POWER key (apo.h) */
        *name = "Auto Power OFF";
        if (apo_min)
            lv_snprintf(t, size, "%d min", apo_min);
        else
            lv_snprintf(t, size, "OFF");
        return 0;
    case F_PTT_LOCK:                    /* the mic and BT PTT: on at every start (tx_guard.h) */
        *name = "PTT Lock";
        lv_snprintf(t, size, "%s", tx_guard_ptt_lock() ? "ON" : "OFF");
        return 0;
    case F_TOT:                         /* the time-out timer, minutes (tx_guard.h) */
        *name = "Time-Out Timer";
        lv_snprintf(t, size, "%d min", tx_guard_tot_min());
        return 0;
    case F_TXPROT:                      /* a safeguard's latch (tx_guard.h): a touch clears it */
        *name = "TX Protection";
        lv_snprintf(t, size, "%s", tx_guard_latched() == TXG_OK ? "OK" : tx_guard_why_text(tx_guard_latched()));
        return 0;
    case F_RDS:                         /* WFM's station name and text, top line */
        *name = "RDS";
        lv_snprintf(t, size, "%s", s.rds_off ? "OFF" : "ON");
        return 0;
    case F_FT8_BG:                      /* FT8 / FT4 decoded with the FT8 page closed (ft8_bg.h) */
        *name = "FT8 in Background";
        lv_snprintf(t, size, "%s", s.ft8_bg ? "ON" : "OFF");
        return 0;
    default:
        *name = i < F_N ? func_not_yet[i] : "";
        lv_snprintf(t, size, "not yet");
        return 1;
    }
}

/* FUNCTION's row @i chosen: its page, the next value, or "not yet" */
static void func_open(int i)
{
    struct settings s;

    settings_get(&s);
    switch (i) {
    case F_REF:
        want(P_REF);
        break;
    case F_AUTO_TS:
        s.dial_fast_off = !s.dial_fast_off;
        settings_set(&s);
        break;
    case F_APO:
        apo_min = apo_next(apo_min);
        s.apo_min = (uint8_t)apo_min;
        settings_set(&s);
        break;
    case F_PTT_LOCK:
        tx_guard_set_ptt_lock(!tx_guard_ptt_lock());
        LOGW("PTT Lock %s (SET > Function)", tx_guard_ptt_lock() ? "on" : "off");
        break;
    case F_TOT: {                       /* the next of 1 2 3 5 10 15 20 30, round */
        static const uint8_t steps[] = { 1, 2, 3, 5, 10, 15, 20, 30 };
        int k = 0;

        while (k < (int)sizeof steps && steps[k] <= tx_guard_tot_min())
            k++;
        tx_guard_set_tot(k < (int)sizeof steps ? steps[k] : steps[0]);
        s.tx_tot_min = (uint8_t)tx_guard_tot_min();
        settings_set(&s);
        break;
    }
    case F_TXPROT: {
        int was = tx_guard_latched();

        if (tx_guard_clear()) {
            menu_ui_note("TX Protection:\nlet go of the PTT first");
        } else if (was != TXG_OK) {
            LOGI("TX Protection: %s cleared (SET > Function)", tx_guard_why_text(was));
            menu_ui_note("TX Protection:\ncleared");
        } else {
            menu_ui_note("TX Protection:\nnothing latched");
        }
        break;
    }
    case F_RDS:
        s.rds_off = !s.rds_off;
        settings_set(&s);
        break;
    case F_FT8_BG:
        s.ft8_bg = !s.ft8_bg;
        settings_set(&s);
        LOGI("FT8 in Background %s (SET > Function)", s.ft8_bg ? "on" : "off");
        break;
    default:
        if (i < F_N) {
            char t[40];

            lv_snprintf(t, sizeof t, "%s: not yet", func_not_yet[i]);
            menu_ui_note(t);
        }
        break;
    }
}

/* ------------------------------------------------------------ My Station */

/* SET > DV My Station (upstream's My Station): who we are on the air, kept
 * in the settings. The call sign (and D-STAR's note to it) goes out in
 * D-STAR, M17 and YSF; the IDs in DMR, NXDN and P25. Not set (empty, 0): those modes do not transmit
 * (menu_ui_tx_missing). */
enum { MY_CALL, MY_NOTE, MY_DMR, MY_NXDN, MY_P25, MY_N };
static const char *const my_names[MY_N] = {
    "My Call Sign", "My Call Note (D-STAR)", "DMR ID", "NXDN ID", "P25 Unit ID",
};
static const uint32_t my_max[MY_N] = { 0, 0, 16776415, 65519, 16777215 };
static int my_editing;                  /* the row whose entry is open */

static uint32_t my_id(const struct settings *s, int i)
{
    return i == MY_DMR ? s->dmr_id : i == MY_NXDN ? s->nxdn_id : s->p25_id;
}

/* the row's value as shown: "VA3BPF", "3027527"; "-" not set */
static void my_value(char *t, int size, int i)
{
    struct settings s;

    settings_get(&s);
    if (i == MY_CALL || i == MY_NOTE)
        lv_snprintf(t, size, "%s", (i == MY_CALL ? s.my_call : s.my_note)[0]
                    ? (i == MY_CALL ? s.my_call : s.my_note) : "-");
    else if (my_id(&s, i))
        lv_snprintf(t, size, "%lu", (unsigned long)my_id(&s, i));
    else
        lv_snprintf(t, size, "-");
}

/* the entry's ENT: the value kept, if it may be */
static void my_done(const char *text)
{
    struct settings s;
    int i = my_editing, n = 0;
    char t[48];

    settings_get(&s);
    if (i == MY_CALL || i == MY_NOTE) {
        char *to = i == MY_CALL ? s.my_call : s.my_note;
        int size = i == MY_CALL ? (int)sizeof s.my_call : (int)sizeof s.my_note;

        while (text[n] && n < size - 1) {
            to[n] = text[n];
            n++;
        }
        while (n > 0 && to[n - 1] == ' ')       /* no spaces at the end */
            n--;
        while (n < size)
            to[n++] = 0;
    } else {
        uint32_t v = 0;

        for (; text[n]; n++)
            v = v * 10 + (uint32_t)(text[n] - '0');
        if (n && (v < 1 || v > my_max[i] || n > 8)) {
            lv_snprintf(t, sizeof t, "%s: 1 .. %lu", my_names[i], (unsigned long)my_max[i]);
            menu_ui_note(t);
            return;
        }
        if (i == MY_DMR)
            s.dmr_id = v;
        else if (i == MY_NXDN)
            s.nxdn_id = (uint16_t)v;
        else
            s.p25_id = v;
    }
    settings_set(&s);
}

static void my_open(int i)
{
    struct settings s;
    char t[12];

    settings_get(&s);
    my_editing = i;
    if (i == MY_CALL || i == MY_NOTE) {
        ui_entry_open(i == MY_CALL ? "MY CALL SIGN" : "MY CALL NOTE", UI_ENTRY_CALL,
                      i == MY_CALL ? s.my_call : s.my_note, i == MY_CALL ? 8 : 4, my_done);
    } else {
        if (my_id(&s, i))
            lv_snprintf(t, sizeof t, "%lu", (unsigned long)my_id(&s, i));
        else
            t[0] = 0;
        ui_entry_open(my_names[i], UI_ENTRY_DIGITS, t, i == MY_NXDN ? 5 : 8, my_done);
    }
}

const char *menu_ui_tx_missing(int mode)
{
    struct settings s;

    settings_get(&s);
    switch (mode) {
    case RADIO_DV: case RADIO_M17: case RADIO_YSF:
        return s.my_call[0] ? 0 : "MY CALL";
    case RADIO_DMR:
        return s.dmr_id ? 0 : "DMR ID";
    case RADIO_NXDN48: case RADIO_NXDN96:
        return s.nxdn_id ? 0 : "NXDN ID";
    case RADIO_P25:
        return s.p25_id ? 0 : "P25 ID";
    default:
        return 0;
    }
}

static void list_open(int i)
{
    char t[48];

    if (pg.at == P_TIME) {
        if (i == T_OFFSET)              /* UTC Offset: the MAIN dial changes it, or stops */
            pg.edit = !pg.edit;
        else if (i == T_NTP)
            menu_ui_note("NTP Function: not yet");
        return;
    }
    if (pg.at == P_FUNC) {
        func_open(i);
        return;
    }
    if (pg.at == P_DVM) {
        pg.dv_mode = i;
        want(P_DVMODE);
        return;
    }
    if (pg.at == P_MYST) {
        my_open(i);
        return;
    }
    if (pg.at == P_DIGI) {
        if (digi_modes[i].page != P_NONE) {
            want(digi_modes[i].page);
        } else {
            lv_snprintf(t, sizeof t, "%s: not yet", digi_modes[i].name);
            menu_ui_note(t);
        }
        return;
    }
    if (pg.at == P_SET) {
        if (set_page(i) != P_NONE) {
            want(set_page(i));
            return;
        }
        if (i == SET_TIME || i == SET_FUNC || i == SET_DVM || i == SET_MYST) {
            pg.sel = pg.top = 0;
            want(i == SET_TIME ? P_TIME : i == SET_FUNC ? P_FUNC : i == SET_DVM ? P_DVM : P_MYST);
            return;
        }
        lv_snprintf(t, sizeof t, "%s: not yet", set_groups[i]);
        menu_ui_note(t);
        return;
    }
    if (i == Q_HISTORY) {
        close_all();
        call_ui_history_open();
    } else if (i == Q_CALL) {           /* OFF -> LINE -> CARD, in place */
        call_ui_set_show((call_ui_show() + 1) % CALL_SHOW_N);
    }
}

static void on_row(lv_event_t *e)
{
    int i = pg.top + (int)(intptr_t)lv_event_get_user_data(e);

    if (i >= pg.n)
        return;
    if (i == pg.sel) {
        list_open(i);                   /* a second touch opens it */
    } else {
        pg.sel = i;
        pg.edit = 0;
    }
}

static void on_up(lv_event_t *e)
{
    (void)e;
    list_move(-1);
}

static void on_down(lv_event_t *e)
{
    (void)e;
    list_move(1);
}

static void build_list(enum page p)
{
    int x = p == P_QUICK ? 52 : 0, w = LV_HOR_RES - x - 66, rh = (LV_VER_RES - TOP - BAR_H) / ROWS;
    lv_obj_t *k;

    pg.list_x = x;
    pg.root = frame(x, p == P_QUICK ? "QUICK MENU" : p == P_TIME ? "TIME SET"
                       : p == P_FUNC ? "FUNCTION" : p == P_DIGI ? "DIGITAL"
                       : p == P_DVM ? "DV MODES" : p == P_MYST ? "DV MY STATION" : "SET");
    pg.n = p == P_QUICK ? (pg.dv ? Q_N : 0) : p == P_TIME ? T_N : p == P_FUNC ? F_N
           : p == P_DIGI ? N_DIGI : p == P_DVM ? DVMODE_N : p == P_MYST ? MY_N : N_SET;
    for (int r = 0; r < ROWS; r++) {
        lv_obj_t *b = ui_box(pg.root, 0, BAR_H + r * rh, w, rh);

        lv_obj_set_style_border_side(b, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_border_color(b, ui_c(UI_EDGE), 0);
        lv_obj_set_style_bg_color(b, ui_c(0x0E6A80), 0);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(b, on_row, LV_EVENT_CLICKED, (void *)(intptr_t)r);
        pg.row[r] = b;
        pg.row_text[r] = ui_text(b, &ui_font_bold_18, UI_FG, "");
        lv_obj_align(pg.row_text[r], LV_ALIGN_LEFT_MID, 14, 0);
        pg.row_value[r] = ui_text(b, &ui_font_bold_16, UI_CYAN, "");
        lv_obj_align(pg.row_value[r], LV_ALIGN_RIGHT_MID, -14, 0);
    }
    pg.thumb = ui_box(pg.root, w - 4, BAR_H, 3, 10);    /* where the page is in the list */
    lv_obj_set_style_bg_opa(pg.thumb, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(pg.thumb, ui_c(UI_DIM), 0);
    k = key(pg.root, w + 6, BAR_H + 4, 56, 84, on_up, 0);
    lv_obj_center(ui_text(k, &ui_font_bold_28, UI_FG, "\xE2\x96\xB2"));
    k = key(pg.root, w + 6, BAR_H + 94, 56, 84, on_down, 0);
    lv_obj_center(ui_text(k, &ui_font_bold_28, UI_FG, "\xE2\x96\xBC"));
    ui_return_icon(key(pg.root, w + 6, LV_VER_RES - TOP - 42, 56, 38, on_return, 0));
}

/* the UTC offset, quarter hours, as "UTC-05:00" */
static void offset_text(char *t, int size, int q)
{
    int m = q < 0 ? -q * 15 : q * 15;

    lv_snprintf(t, size, "UTC%c%02d:%02d", q < 0 ? '-' : '+', m / 60, m % 60);
}

static int utc_offset(void)
{
    struct settings s;

    settings_get(&s);
    return s.utc_offset_q;
}

/* the MAIN dial while TIME SET's value is being changed: @steps quarter hours */
static void offset_move(int steps)
{
    struct settings s;
    int q;

    settings_get(&s);
    q = s.utc_offset_q + steps;
    s.utc_offset_q = (int8_t)(q < -56 ? -56 : q > 56 ? 56 : q);    /* UTC-14:00 .. UTC+14:00 */
    settings_set(&s);
}

/* TIME SET's row @i: its name, its value into @t; 1 when it is greyed */
static int time_row(int i, const char **name, char *t, int size)
{
    static const char *const names[T_N] = {
        "UTC Offset", "Date (UTC)", "Time (UTC)", "Local Time", "GPS Time Sync", "NTP Function",
    };
    uint32_t now = (uint32_t)xTaskGetTickCount() * portTICK_PERIOD_MS;  /* as gps.c's */

    *name = i >= 0 && i < T_N ? names[i] : "";
    switch (i) {
    case T_OFFSET: offset_text(t, size, utc_offset()); return 0;
    case T_DATE:   timeset_date(t, size, &gps, now); return 0;
    case T_UTC:    timeset_utc(t, size, &gps, now); return 0;
    case T_LOCAL:  timeset_local(t, size, &gps, now, utc_offset()); return 0;
    case T_SYNC:   timeset_sync(t, size, &gps, now); return 0;
    default:       lv_snprintf(t, size, "not yet"); return 1;     /* NTP: Wi-Fi has none yet */
    }
}

static void list_update(void)
{
    char t[32];
    int pages = (pg.n + ROWS - 1) / ROWS, h = LV_VER_RES - TOP - BAR_H;

    for (int r = 0; r < ROWS; r++) {
        int i = pg.top + r;
        const char *name = "", *value = "";
        int grey = 0, editing;

        if (i < pg.n) {
            if (pg.at == P_TIME) {
                grey = time_row(i, &name, t, sizeof t);
                value = t;
            } else if (pg.at == P_FUNC) {
                grey = func_row(i, &name, t, sizeof t);
                value = t;
            } else if (pg.at == P_MYST) {
                name = my_names[i];
                my_value(t, sizeof t, i);
                value = t;
            } else if (pg.at == P_SET) {
                name = set_groups[i];
            } else if (pg.at == P_DIGI) {
                name = digi_modes[i].name;
                value = digi_modes[i].what;
            } else if (pg.at == P_DVM) {
                name = dvmode_ui_name(i);
                dvmode_ui_summary(i, t, sizeof t);
                value = t;
            } else {
                name = quick_name(i);
                if (i == Q_CALL)
                    value = call_ui_show_name(call_ui_show());
            }
        } else if (pg.at == P_QUICK && !pg.n && r == 0) {
            name = "Nothing for this mode yet";
        }
        lv_label_set_text(pg.row_text[r], name);
        lv_obj_set_style_text_color(pg.row_text[r], ui_c(grey ? UI_FAINT : i < pg.n ? UI_FG : UI_DIM), 0);
        lv_label_set_text(pg.row_value[r], value);
        editing = pg.at == P_TIME && pg.edit && i == T_OFFSET;
        lv_obj_set_style_text_color(pg.row_value[r], ui_c(grey ? UI_FAINT : editing ? UI_AMBER : UI_CYAN), 0);
        lv_obj_set_style_bg_opa(pg.row[r], i == pg.sel && i < pg.n ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
    if (pages < 1)
        pages = 1;
    lv_snprintf(t, sizeof t, "%d/%d", pg.top / ROWS + 1, pages);
    lv_label_set_text(pg.page_no, t);
    lv_obj_set_height(pg.thumb, h / pages);
    lv_obj_set_y(pg.thumb, BAR_H + (pg.top / ROWS) * h / pages);
}

/* ------------------------------------------------------------ the outside */

void menu_ui_open(void)
{
    /* the MENU key: open, or the other page */
    want(pg.at == P_MENU1 ? P_MENU2 : P_MENU1);
}

void menu_ui_quick(void)
{
    if (pg.at == P_QUICK) {
        close_all();
    } else {
        pg.sel = pg.top = 0;
        want(P_QUICK);
    }
}

int menu_ui_is_open(void)
{
    return pg.at != P_NONE;
}

int menu_ui_input(const struct input_event *e)
{
    if (pg.at == P_NONE)
        return 0;
    if (ui_popup_is_open() && pg.at == P_MYST) {        /* the entry over My Station */
        if (e->type == INPUT_KEY && e->value && e->id == KEY_EXIT)
            ui_popup_close();
        return 1;
    }
    if (e->type == INPUT_DIAL && e->id == DIAL_MAIN) {
        static int counts;              /* a step a detent (4 counts) */

        counts += e->value;
        if (counts / 4) {
            if (pg.at == P_MENU1 || pg.at == P_MENU2)
                want(counts > 0 ? P_MENU2 : P_MENU1);
            else if (pg.at == P_TIME && pg.edit)
                offset_move(counts / 4);
            else if (pg.at == P_REF)
                refcal_ui_dial(counts / 4);
            else if (pg.at == P_MEM)
                memory_ui_dial(counts / 4);
            else if (pg.at == P_DVMEM)
                dvmem_ui_dial(counts / 4);
            else if (pg.at == P_REC)
                rec_ui_dial(counts / 4);
            else if (pg.at == P_DVMODE)
                dvmode_ui_dial(counts / 4);
            else if (pg.at == P_PIC)
                pic_ui_dial(counts / 4);
            else if (pg.at == P_DMM)
                dmm_ui_dial(counts / 4);        /* the alarm limit picked */
            else if (IS_LIST(pg.at))
                list_move(counts / 4);
        }
        counts %= 4;
        return 1;
    }
    if (e->type == INPUT_DIAL && e->id == DIAL_MULTI && pg.at == P_FT8) {
        ft8_ui_dial(e->value);          /* MULTI: picks a decode */
        return 1;
    }
    if (e->type == INPUT_DIAL && e->id == DIAL_MULTI && (pg.at == P_CW || pg.at == P_RTTY)) {
        if (pg.at == P_CW)
            cw_ui_dial(e->value);       /* MULTI: the pitch, 10 Hz a step */
        else
            rtty_ui_dial(e->value);     /* MULTI: the mark */
        return 1;
    }
    if (e->type == INPUT_DIAL && e->id == DIAL_MULTI && pg.at == P_DVMEM) {
        dvmem_ui_dial(e->value);        /* MULTI: picks a repeater */
        return 1;
    }
    if (e->type == INPUT_DIAL && e->id == DIAL_MULTI && pg.at == P_APRS) {
        aprs_ui_dial(e->value);         /* MULTI: the list, or the radar's range */
        return 1;
    }
    if (e->type == INPUT_DIAL && e->id == DIAL_MULTI && pg.at == P_WSPR) {
        wspr_ui_dial(e->value);         /* MULTI: picks a spot */
        return 1;
    }
    if (e->type == INPUT_DIAL && e->id == DIAL_MULTI && pg.at == P_BBS) {
        bbs_ui_dial(e->value);          /* MULTI: the pick, or scrolling */
        return 1;
    }
    if (e->type == INPUT_DIAL && e->id == DIAL_MULTI && pg.at == P_HELL) {
        hell_ui_dial(e->value);         /* MULTI: the tone, 10 Hz a step */
        return 1;
    }
    if (e->type == INPUT_DIAL && e->id == DIAL_MULTI && pg.at == P_SSTV) {
        sstv_ui_dial(e->value);         /* MULTI: the saved pictures, when viewing */
        return 1;
    }
    if (e->type == INPUT_DIAL)
        return 1;                       /* the other knobs: nothing under a page */
    if (e->type != INPUT_KEY)
        return 0;
    if (!e->value)
        return 1;                       /* acts on the key going down */
    switch (e->id) {
    case KEY_EXIT:
        if (pg.at == P_TIME && pg.edit)
            pg.edit = 0;
        else if (pg.at == P_STATION && station_ui_back())
            ;                           /* the keyboard closed first */
        else if (pg.at == P_CS && cs_ui_back())
            ;                           /* the keyboard or the RX>CS list closed first */
        else if (pg.at == P_DTMF && dtmf_ui_back())
            ;                           /* the keypad closed first */
        else if (pg.at == P_DMM && dmm_ui_back())
            ;                           /* the alarm limit let go first */
        else if (pg.at == P_TIME || pg.at == P_FUNC || pg.at == P_MYST || is_set_page(pg.at))
            want(P_SET);
        else if (pg.at == P_REF)
            want(P_FUNC);
        else if (pg.at == P_DVM)
            dvm_exit_to_set();
        else if (pg.at == P_DVMODE)
            dvmode_exit();
        else if (pg.at == P_WLAN) {
            if (!wifi_ui_back())        /* the list or the keyboard first */
                want(P_SET);
        } else if (pg.at == P_SSTV) {
            if (!sstv_ui_back())        /* the saved pictures first */
                want(P_DIGI);
        } else if (pg.at == P_FT8 || pg.at == P_CW || pg.at == P_RTTY || pg.at == P_APRS || pg.at == P_BBS ||
                   pg.at == P_HELL || pg.at == P_HOME || pg.at == P_WSPR || pg.at == P_DMM)
            want(P_DIGI);
        else if (pg.at == P_WORLD)
            close_all();                /* the world map: straight back to the radio */
        else if (pg.at == P_HOTSPOT) {
            if (!hotspot_ui_back())     /* the keyboard first */
                want(P_MENU2);
        } else if (pg.at == P_GPS || pg.at == P_DIGI || pg.at == P_CS || pg.at == P_DVMEM ||
                 pg.at == P_REPLY || pg.at == P_DTMF)
            want(P_MENU2);
        else if (pg.at == P_PIC) {
            if (!pic_ui_back())         /* the viewer first */
                want(P_MENU2);
        }
        else if (pg.at == P_MEM || pg.at == P_SCAN || pg.at == P_METER || pg.at == P_SWR ||
                 pg.at == P_MPAD || pg.at == P_AUDIO || pg.at == P_REC)
            want(P_MENU1);
        else if (pg.at == P_SET)
            want(P_MENU1);
        else
            close_all();
        return 1;
    case KEY_MENU:
        if (pg.at == P_QUICK || pg.at == P_SET)
            want(P_MENU1);
        else
            menu_ui_open();
        return 1;
    case KEY_QUICK:
        menu_ui_quick();
        return 1;
    case KEY_MULTI_PUSH:                /* MULTI pushed: the choice opens, as a second touch */
        if (IS_LIST(pg.at) && pg.sel < pg.n)
            list_open(pg.sel);
        else if (pg.at == P_MEM)
            memory_ui_push();
        else if (pg.at == P_DVMEM)
            dvmem_ui_push();            /* USE */
        else if (pg.at == P_FT8)
            ft8_ui_push();              /* answer the decode picked */
        else if (pg.at == P_BBS)
            bbs_ui_push();              /* the message picked opened */
        return 1;
    default:
        return 0;                       /* the others go on to the main screen */
    }
}

void menu_ui_update(int dv)
{
    pg.dv = dv;
    if (note && xTaskGetTickCount() - note_at > pdMS_TO_TICKS(NOTE_MS)) {
        lv_obj_delete(note);
        note = 0;
    }
    if (pg.close || pg.want != P_NONE) {
        if (pg.root)
            lv_obj_delete(pg.root);
        if (pg.at == P_GPS)
            gps_ui_closed();
        if (pg.at == P_REF)
            refcal_ui_closed();
        if (pg.at == P_WLAN)
            wifi_ui_closed();
        if (pg.at == P_BATT)
            battery_ui_closed();
        if (pg.at == P_BT)
            bt_ui_closed();
        if (pg.at == P_OTHERS)
            others_ui_closed();
        if (pg.at == P_DISP)
            display_ui_closed();
        if (pg.at == P_SD)
            sdcard_ui_closed();
        if (pg.at == P_CONN)
            conn_ui_closed();
        if (pg.at == P_TONE)
            tone_ui_closed();
        if (pg.at == P_MEM)
            memory_ui_closed();
        if (pg.at == P_SCAN)
            scan_ui_closed();
        if (pg.at == P_FT8)
            ft8_ui_closed();
        if (pg.at == P_CW)
            cw_ui_closed();
        if (pg.at == P_RTTY)
            rtty_ui_closed();
        if (pg.at == P_APRS)
            aprs_ui_closed();
        if (pg.at == P_WSPR)
            wspr_ui_closed();
        if (pg.at == P_BBS)
            bbs_ui_closed();
        if (pg.at == P_HELL)
            hell_ui_closed();
        if (pg.at == P_SSTV)
            sstv_ui_closed();
        if (pg.at == P_HOME)
            home_ui_closed();
        if (pg.at == P_METER)
            meter_ui_closed();
        if (pg.at == P_SWR)
            swr_ui_closed();
        if (pg.at == P_MPAD)
            mpad_ui_closed();
        if (pg.at == P_LOG)
            log_ui_closed();
        if (pg.at == P_STATION)
            station_ui_closed();
        if (pg.at == P_AUDIO)
            audio_ui_closed();
        if (pg.at == P_REC)
            rec_ui_closed();
        if (pg.at == P_DVMODE)
            dvmode_ui_closed();
        if (pg.at == P_CS)
            cs_ui_closed();
        if (pg.at == P_DVMEM)
            dvmem_ui_closed();
        if (pg.at == P_DVSET)
            dv_set_ui_closed();
        if (pg.at == P_DVRPT)
            dv_rpt_ui_closed();         /* back to the output */
        if (pg.at == P_REPLY)
            dv_reply_ui_closed();
        if (pg.at == P_DTMF)
            dtmf_ui_closed();
        if (pg.at == P_PIC)
            pic_ui_closed();
        if (pg.at == P_HOTSPOT)
            hotspot_ui_closed();
        if (pg.at == P_WORLD)
            world_ui_closed();
        if (pg.at == P_DMM)
            dmm_ui_closed();
        pg.root = 0;
        pg.at = P_NONE;
        pg.edit = 0;
        if (!pg.close) {
            if (ui_popup_is_open())
                ui_popup_close();
            pg.at = pg.want;
            if (pg.at == P_MENU1 || pg.at == P_MENU2)
                build_menu(pg.at == P_MENU2);
            else if (pg.at == P_GPS)
                build_gps();
            else if (pg.at == P_REF)
                build_ref();
            else if (pg.at == P_WLAN)
                build_wlan();
            else if (pg.at == P_BATT)
                build_batt();
            else if (pg.at == P_BT)
                build_bt();
            else if (pg.at == P_OTHERS)
                build_others();
            else if (pg.at == P_DISP)
                build_disp();
            else if (pg.at == P_SD)
                build_sd();
            else if (pg.at == P_CONN)
                build_conn();
            else if (pg.at == P_TONE)
                build_tone();
            else if (pg.at == P_MEM)
                build_mem();
            else if (pg.at == P_SCAN)
                build_scan();
            else if (pg.at == P_FT8)
                build_ft8();
            else if (pg.at == P_CW)
                build_cw();
            else if (pg.at == P_RTTY)
                build_rtty();
            else if (pg.at == P_APRS)
                build_aprs();
            else if (pg.at == P_WSPR)
                build_wspr();
            else if (pg.at == P_BBS)
                build_bbs();
            else if (pg.at == P_HELL)
                build_hell();
            else if (pg.at == P_SSTV)
                build_sstv();
            else if (pg.at == P_HOME)
                build_home();
            else if (pg.at == P_METER)
                build_meter();
            else if (pg.at == P_SWR)
                build_swr();
            else if (pg.at == P_MPAD)
                build_mpad();
            else if (pg.at == P_LOG)
                build_log();
            else if (pg.at == P_STATION)
                build_station();
            else if (pg.at == P_AUDIO)
                build_audio();
            else if (pg.at == P_REC)
                build_rec();
            else if (pg.at == P_DVMODE)
                build_dvmode();
            else if (pg.at == P_CS)
                build_cs();
            else if (pg.at == P_DVMEM)
                build_dvmem();
            else if (pg.at == P_DVSET)
                build_dvset();
            else if (pg.at == P_DVRPT)
                build_dvrpt();
            else if (pg.at == P_REPLY)
                build_reply();
            else if (pg.at == P_DTMF)
                build_dtmf();
            else if (pg.at == P_PIC)
                build_pic();
            else if (pg.at == P_HOTSPOT)
                build_hotspot();
            else if (pg.at == P_WORLD)
                build_world();
            else if (pg.at == P_DMM)
                build_dmm();
            else
                build_list(pg.at);
        }
        pg.close = 0;
        pg.want = P_NONE;
    }
    if (IS_LIST(pg.at))
        list_update();
    if (pg.at == P_GPS)
        gps_ui_update();
    if (pg.at == P_REF)
        refcal_ui_update();
    if (pg.at == P_WLAN)
        wifi_ui_update();
    if (pg.at == P_BATT)
        battery_ui_update();
    if (pg.at == P_BT)
        bt_ui_update();
    if (pg.at == P_OTHERS)
        others_ui_update();
    if (pg.at == P_DISP)
        display_ui_update();
    if (pg.at == P_SD)
        sdcard_ui_update();
    if (pg.at == P_CONN)
        conn_ui_update();
    if (pg.at == P_TONE)
        tone_ui_update();
    if (pg.at == P_MEM)
        memory_ui_update();
    if (pg.at == P_SCAN)
        scan_ui_update();
    if (pg.at == P_FT8)
        ft8_ui_update();
    if (pg.at == P_CW)
        cw_ui_update();
    if (pg.at == P_RTTY)
        rtty_ui_update();
    if (pg.at == P_APRS)
        aprs_ui_update();
    if (pg.at == P_WSPR)
        wspr_ui_update();
    if (pg.at == P_BBS)
        bbs_ui_update();
    if (pg.at == P_HELL)
        hell_ui_update();
    if (pg.at == P_SSTV)
        sstv_ui_update();
    if (pg.at == P_HOME)
        home_ui_update();
    if (pg.at == P_METER)
        meter_ui_update();
    if (pg.at == P_SWR)
        swr_ui_update();
    if (pg.at == P_MPAD)
        mpad_ui_update();
    if (pg.at == P_LOG)
        log_ui_update();
    if (pg.at == P_STATION)
        station_ui_update();
    if (pg.at == P_AUDIO)
        audio_ui_update();
    if (pg.at == P_REC)
        rec_ui_update();
    if (pg.at == P_DVMODE)
        dvmode_ui_update();
    if (pg.at == P_CS)
        cs_ui_update();
    if (pg.at == P_DVMEM)
        dvmem_ui_update();
    if (pg.at == P_DVSET)
        dv_set_ui_update();
    if (pg.at == P_DVRPT)
        dv_rpt_ui_update();
    if (pg.at == P_REPLY)
        dv_reply_ui_update();
    if (pg.at == P_DTMF)
        dtmf_ui_update();
    if (pg.at == P_PIC)
        pic_ui_update();
    if (pg.at == P_HOTSPOT)
        hotspot_ui_update();
    if (pg.at == P_WORLD)
        world_ui_update();
    if (pg.at == P_DMM)
        dmm_ui_update();
    dmm_ui_tick();                      /* the DMM alarm's bubble, the page open or not */
}
