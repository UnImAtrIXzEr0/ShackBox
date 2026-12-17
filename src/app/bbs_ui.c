/* The BBS page: see bbs_ui.h */
#include "FreeRTOS.h"
#include "task.h"
#include "bbs.h"
#include "bbs_ui.h"
#include "heap_room.h"
#include "lib.h"
#include "menu_ui.h"
#include "popup.h"
#include "radio.h"
#include "settings.h"
#include "theme.h"
#include "sd_paths.h"

#define ROWS    7
#define ROW_H   22
#define KEYS_X  (LV_HOR_RES - 70)
#define LIST_W  (KEYS_X - 6)
#define SEL_BG  0x0E6A80                /* the row picked, as MEMORY's */
#define ARM_MS  3000                    /* DEL's second press within this */
#define DRAW_MS 1000                    /* the ages move on */

enum view { V_HEARD, V_CONN, V_MAIL, V_READ };
static const char *const view_name[] = { "HEARD", "CONNECTS", "MAIL", "READ" };

/* the page's copies: from the heap while the page is open (the BBS's own
 * memory, bbs.c, stays: it runs with its page closed) */
struct mem {
    struct bbs_snap snap;
    sbx_bbs_msg msg;                   /* the one being read */
    char body[sizeof ((sbx_bbs_msg *)0)->body + 1];
};
static struct mem *M;
static enum view view = V_HEARD;        /* kept from one opening to the next */

static struct {
    lv_obj_t *root, *title, *on_key, *mon_key, *mon_l, *who, *band, *status;
    lv_obj_t *row[ROWS], *time[ROWS], *text[ROWS];
    lv_obj_t *reader, *r_head, *r_subj, *r_body;
    lv_obj_t *read_l, *del_l;
    void (*exit)(void);
    uint32_t seq_shown;
    TickType_t drawn_at, armed_at;
    int dirty, first, armed;
    uint16_t sel;                       /* MAIL: the message picked (its number), 0 none */
    int scroll;                         /* READ: the body's first line shown */
} a;

/* ------------------------------------------------------------ helpers */

static lv_obj_t *clipped(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int w)
{
    lv_obj_t *l = ui_text(parent, font, colour, "");

    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(l, w);
    return l;
}

static lv_obj_t *key(int y, int h, lv_event_cb_t cb, const char *name, lv_obj_t **label)
{
    lv_obj_t *k = ui_box(a.root, KEYS_X, y, 64, h), *l = 0;

    ui_tile_style(k, UI_TILE_NORMAL);
    lv_obj_set_style_bg_color(k, ui_c(0x34445C), LV_STATE_PRESSED);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, 0);
    if (name) {
        l = ui_text(k, &ui_font_bold_16, UI_FG, name);
        lv_obj_center(l);
    }
    if (label)
        *label = l;
    return k;
}

/* "12:34" UTC when it was known, else how long ago: "5s", "3m", "2h" */
static void when(char *t, int size, int utc_min, uint32_t at_s)
{
    uint32_t age = M->snap.now_s - at_s;

    if (utc_min >= 0) {
        bbs_utc_text(t, utc_min);
        return;
    }
    if (age < 60)
        format(t, size, "%lus", (unsigned long)age);
    else if (age < 3600)
        format(t, size, "%lum", (unsigned long)(age / 60));
    else
        format(t, size, "%luh", (unsigned long)(age / 3600));
}

static int n_rows(void)                 /* the current list's length */
{
    return view == V_HEARD ? M->snap.mon.n_heard : view == V_CONN ? M->snap.mon.n_tries
           : view == V_MAIL ? M->snap.n_msgs : 0;
}

/* MAIL's row r (newest first) as an index of head[] */
static const struct bbs_head *mail_row(int r)
{
    int i = M->snap.n_msgs - 1 - r;

    return i >= 0 && i < M->snap.n_msgs && i < BBS_MSGS ? &M->snap.head[i] : 0;
}

static int sel_row(void)
{
    for (int r = 0; r < M->snap.n_msgs; r++) {
        const struct bbs_head *h = mail_row(r);

        if (h && a.sel && h->number == a.sel)
            return r;
    }
    return -1;
}

static void pick(int r)
{
    const struct bbs_head *h = mail_row(r);

    if (!h)
        return;
    a.sel = h->number;
    if (r < a.first)
        a.first = r;
    if (r >= a.first + ROWS)
        a.first = r - ROWS + 1;
    a.armed = 0;
    a.dirty = 1;
}

/* ------------------------------------------------------------ views */

static void set_view(enum view v)
{
    view = v;
    a.first = 0;
    a.scroll = 0;
    a.armed = 0;
    if (v == V_READ) {
        lv_obj_clear_flag(a.reader, LV_OBJ_FLAG_HIDDEN);
        for (int r = 0; r < ROWS; r++)
            lv_obj_add_flag(a.row[r], LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(a.reader, LV_OBJ_FLAG_HIDDEN);
        for (int r = 0; r < ROWS; r++)
            lv_obj_clear_flag(a.row[r], LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(a.read_l, v == V_READ ? "BACK" : "READ");
    a.dirty = 1;
}

static void open_msg(void)
{
    if (a.sel && !bbs_get(a.sel, &M->msg)) {
        bbs_mark_read(a.sel);           /* the owner read it, as the BBS's R would mark it */
        set_view(V_READ);
    } else {
        menu_ui_note("BBS: pick a message first");
    }
}

/* ------------------------------------------------------------ the keys */

static void on_view(lv_event_t *e)
{
    (void)e;
    set_view(view == V_HEARD ? V_CONN : view == V_CONN ? V_MAIL : V_HEARD);
}

static void on_read(lv_event_t *e)
{
    (void)e;
    if (view == V_READ)
        set_view(V_MAIL);
    else if (view == V_MAIL)
        open_msg();
    else
        set_view(V_MAIL);
}

static void on_del(lv_event_t *e)
{
    uint16_t n = view == V_READ ? M->msg.number : view == V_MAIL ? a.sel : 0;
    char t[48];

    (void)e;
    if (!n || (view == V_MAIL && sel_row() < 0)) {
        menu_ui_note("BBS: pick a message in MAIL first");
        return;
    }
    if (!a.armed || xTaskGetTickCount() - a.armed_at > pdMS_TO_TICKS(ARM_MS)) {
        a.armed = 1;
        a.armed_at = xTaskGetTickCount();
        a.dirty = 1;
        return;
    }
    a.armed = 0;
    if (bbs_delete(n)) {
        menu_ui_note("BBS: not deleted (the card is behind): again in a moment");
    } else {
        format(t, sizeof t, "BBS: message %u deleted", (unsigned)n);
        menu_ui_note(t);
        a.sel = 0;
        if (view == V_READ)
            set_view(V_MAIL);
    }
    a.dirty = 1;
}

static void on_ssid(lv_event_t *e)
{
    struct settings s;

    (void)e;
    settings_get(&s);
    s.bbs_ssid = bbs_ssid_value((bbs_ssid(&s) + 1) % 16);
    settings_set(&s);
    a.dirty = 1;                        /* the call follows within half a second */
}

static void on_on(lv_event_t *e)
{
    (void)e;
    menu_ui_note("BBS: TX locked (bench check first)");
}

static void on_mon(lv_event_t *e)
{
    (void)e;
    bbs_listen(!bbs_listening());
    a.dirty = 1;
}

static void on_return(lv_event_t *e)
{
    (void)e;
    if (a.exit)
        a.exit();
}

static void on_row(lv_event_t *e)
{
    int r = a.first + (int)(intptr_t)lv_event_get_user_data(e);
    const struct bbs_head *h;

    if (view != V_MAIL) {
        menu_ui_note("Rows open in the MAIL view");
        return;
    }
    if (!(h = mail_row(r)))
        return;                         /* an empty row */
    if (h->number == a.sel)
        open_msg();                     /* a second touch opens it */
    else
        pick(r);
}

/* ------------------------------------------------------------ building */

void bbs_ui_build(lv_obj_t *root, int top, void (*exit)(void))
{
    lv_obj_t *l;
    int y;

    memset(&a, 0, sizeof a);
    a.root = root;
    a.exit = exit;
    bbs_start();                        /* the first time: everything starts */
    if (!M && heap_room(sizeof *M) && (M = pvPortMalloc(sizeof *M)))
        memset(M, 0, sizeof *M);
    if (!M || !bbs_started()) {
        l = ui_text(root, &ui_font_bold_16, UI_AMBER, HEAP_NO_ROOM);
        lv_obj_center(l);
        ui_return_icon(key(top + 172, UI_POPUP_RETURN_H, on_return, 0, 0));
        a.root = 0;
        return;
    }
    a.title = ui_text(root, &ui_font_bold_16, UI_CYAN, "");
    lv_obj_set_pos(a.title, 8, 2);
    /* the ON switch, greyed: transmit is locked */
    y = top + 2;
    a.on_key = ui_box(root, 6, y, 74, 20);
    ui_tile_style(a.on_key, UI_TILE_OFF);
    lv_obj_add_flag(a.on_key, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(a.on_key, on_on, LV_EVENT_CLICKED, 0);
    lv_obj_center(ui_text(a.on_key, &ui_font_semi_14, UI_FAINT, "BBS OFF"));
    l = ui_text(root, &ui_font_semi_14, UI_DIM, "TX locked (bench check first)");
    lv_obj_set_pos(l, 88, y + 1);
    a.mon_key = ui_box(root, LIST_W - 72, y, 72, 20);
    ui_tile_style(a.mon_key, UI_TILE_NORMAL);
    lv_obj_add_flag(a.mon_key, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(a.mon_key, on_mon, LV_EVENT_CLICKED, 0);
    a.mon_l = ui_text(a.mon_key, &ui_font_semi_14, UI_FG, "");
    lv_obj_center(a.mon_l);
    /* who we are, and the band lock */
    a.who = clipped(root, &ui_font_semi_14, UI_CYAN, 96);
    lv_obj_set_pos(a.who, 8, top + 25);
    a.band = clipped(root, &ui_font_semi_12, UI_FG, LIST_W - 108);
    lv_obj_set_pos(a.band, 108, top + 27);
    /* the lists' rows */
    y = top + 44;
    for (int r = 0; r < ROWS; r++) {
        lv_obj_t *b = ui_box(root, 0, y + r * ROW_H, LIST_W, ROW_H);

        lv_obj_set_style_border_side(b, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_border_color(b, ui_c(UI_EDGE_DIM), 0);
        lv_obj_set_style_bg_color(b, ui_c(SEL_BG), 0);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(b, on_row, LV_EVENT_CLICKED, (void *)(intptr_t)r);
        a.row[r] = b;
        a.time[r] = clipped(b, &ui_font_semi_12, UI_AMBER, 42);
        lv_obj_set_pos(a.time[r], 6, 4);
        a.text[r] = clipped(b, &ui_font_semi_14, UI_FG, LIST_W - 56);
        lv_obj_set_pos(a.text[r], 50, 2);
    }
    /* the reader, over the rows */
    a.reader = ui_box(root, 0, y, LIST_W, ROWS * ROW_H);
    a.r_head = clipped(a.reader, &ui_font_semi_14, UI_CYAN, LIST_W - 12);
    lv_obj_set_pos(a.r_head, 6, 2);
    a.r_subj = clipped(a.reader, &ui_font_bold_16, UI_FG, LIST_W - 12);
    lv_obj_set_pos(a.r_subj, 6, 20);
    a.r_body = ui_text(a.reader, &ui_font_semi_14, UI_FG, "");
    lv_label_set_long_mode(a.r_body, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(a.r_body, LIST_W - 12);
    lv_obj_set_pos(a.r_body, 6, 42);
    lv_obj_set_height(a.r_body, ROWS * ROW_H - 44);
    a.status = clipped(root, &ui_font_semi_12, UI_DIM, LIST_W - 8);
    lv_obj_set_pos(a.status, 8, y + ROWS * ROW_H + 2);
    /* the keys */
    key(top + 2, 36, on_view, "VIEW", 0);
    key(top + 42, 36, on_read, "READ", &a.read_l);
    key(top + 82, 36, on_del, "DEL", &a.del_l);
    key(top + 122, 36, on_ssid, "SSID", 0);
    ui_return_icon(key(top + 172, UI_POPUP_RETURN_H, on_return, 0, 0));
    a.seq_shown = bbs_seq() - 1;        /* draw at once */
    set_view(view == V_READ ? V_MAIL : view);
}

/* ------------------------------------------------------------ drawing */

static void row_set(int r, const char *time, const char *text, uint32_t colour, int picked)
{
    lv_label_set_text(a.time[r], time);
    lv_label_set_text(a.text[r], text);
    lv_obj_set_style_text_color(a.text[r], ui_c(colour), 0);
    lv_obj_set_style_bg_opa(a.row[r], picked ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
}

static void draw_heard(void)
{
    const struct bbs_mon *m = &M->snap.mon;
    char t[8];

    for (int r = 0; r < ROWS; r++) {
        int i = a.first + r;

        if (i >= m->n_heard || i >= BBS_HEARD) {
            row_set(r, "", r == 0 && !m->n_heard ? (M->snap.listening ? "Nothing heard yet" : "The monitor is off: MON")
                                               : "", UI_DIM, 0);
            continue;
        }
        when(t, sizeof t, m->heard[i].utc_min, m->heard[i].at_s);
        row_set(r, t, m->heard[i].line, m->heard[i].to_us ? UI_AMBER : UI_FG, 0);
    }
}

static void draw_conn(void)
{
    const struct bbs_mon *m = &M->snap.mon;
    char t[8], line[96];

    for (int r = 0; r < ROWS; r++) {
        int i = a.first + r;
        const struct bbs_try *c;

        if (i >= m->n_tries || i >= BBS_TRIES) {
            if (r == 0 && !m->n_tries) {
                if (M->snap.call[0])
                    format(line, sizeof line, "No connect requests to %s yet", M->snap.call);
                else
                    format(line, sizeof line, "Set My Call first (SET > My Station)");
                row_set(r, "", line, UI_DIM, 0);
            } else {
                row_set(r, "", "", UI_DIM, 0);
            }
            continue;
        }
        c = &m->tries[i];
        when(t, sizeof t, c->utc_min, c->last_s);
        format(line, sizeof line, "%s  x%u  %s", c->from, (unsigned)c->count,
               c->answer ? "would have answered" : "band locked: would not answer");
        row_set(r, t, line, c->answer ? UI_AMBER : UI_FG, 0);
    }
}

static void draw_mail(void)
{
    char t[8], line[96];
    int sel = sel_row();

    if (sel < 0)
        a.sel = 0;
    for (int r = 0; r < ROWS; r++) {
        int i = a.first + r;
        const struct bbs_head *h = mail_row(i);

        if (!h) {
            row_set(r, "", r == 0 && !M->snap.n_msgs ? "No mail" : "", UI_DIM, 0);
            continue;
        }
        format(t, sizeof t, "#%u", (unsigned)h->number);
        format(line, sizeof line, "%s%s > %s  %s", h->read ? "" : "NEW ", h->from, h->to, h->subject);
        row_set(r, t, line, h->read ? UI_FG : UI_CYAN, i == sel);
    }
}

static void draw_read(void)
{
    const sbx_bbs_msg *m = &M->msg;
    char t[64];
    int lines = 0, k = 0;

    format(t, sizeof t, "#%u  from %s  to %s", (unsigned)m->number, m->from, m->to);
    lv_label_set_text(a.r_head, t);
    lv_label_set_text(a.r_subj, m->subject[0] ? m->subject : "(no subject)");
    /* the body from line a.scroll, its CRs as line breaks */
    for (int i = 0; i < (int)sizeof m->body && m->body[i]; i++) {
        char c = m->body[i];

        if (lines < a.scroll) {
            lines += c == '\r';
            continue;
        }
        if (k < (int)sizeof M->body - 1)
            M->body[k++] = c == '\r' ? '\n' : c;
    }
    if (a.scroll > lines) {             /* past the end: back to its last line */
        a.scroll = lines;
        a.dirty = 1;
    }
    M->body[k] = 0;
    lv_label_set_text(a.r_body, M->body);
}

static void draw_status(void)
{
    const struct bbs_snap *s = &M->snap;
    char t[112], card[48];

    switch (s->card) {
    case BBS_CARD_WAIT:
        format(card, sizeof card, "reading the card");
        break;
    case BBS_CARD_NONE:
        format(card, sizeof card, "no card: kept in RAM only");
        break;
    case BBS_CARD_ERR:
        format(card, sizeof card, "card error %d", s->card_err);
        break;
    default: {
        char where[24];

        sdp_path(SDP_BBS, SDP_AT_WRITE, where, sizeof where);
        if (s->card_err)
            format(card, sizeof card, "card error %d", s->card_err);
        else if (s->bad_files || s->dropped)
            format(card, sizeof card, "%s: %u skipped, %u not kept", where, (unsigned)s->bad_files,
                   (unsigned)s->dropped);
        else
            format(card, sizeof card, "%s", where);
        break;
    }
    }
    if (view == V_MAIL || view == V_READ)
        format(t, sizeof t, "%d messages; %s", s->n_msgs, card);
    else
        format(t, sizeof t, "%lu frames heard, %lu connect requests%s", (unsigned long)s->mon.frames,
               (unsigned long)s->mon.requests, s->listening ? "" : "; monitor off");
    lv_label_set_text(a.status, t);
}

static void draw_top(void)
{
    const struct bbs_snap *s = &M->snap;
    char t[112];
    uint32_t hz = s->hz;

    if (view == V_READ)
        format(t, sizeof t, "READ #%u", (unsigned)M->msg.number);
    else
        format(t, sizeof t, "%s", view_name[view]);
    lv_label_set_text(a.title, t);
    lv_label_set_text(a.mon_l, s->listening ? "MON ON" : "MON OFF");
    lv_obj_set_style_text_color(a.mon_l, ui_c(s->listening ? UI_GREEN : UI_DIM), 0);
    if (s->call_state == -1) {
        lv_label_set_text(a.who, "No call");
        lv_obj_set_style_text_color(a.who, ui_c(UI_AMBER), 0);
    } else if (s->call_state == -2) {
        lv_label_set_text(a.who, "Bad call");
        lv_obj_set_style_text_color(a.who, ui_c(UI_AMBER), 0);
    } else {
        lv_label_set_text(a.who, s->call);
        lv_obj_set_style_text_color(a.who, ui_c(UI_CYAN), 0);
    }
    if (s->call_state == -1)
        format(t, sizeof t, "Set My Call first (SET > My Station)");
    else if (s->call_state == -2)
        format(t, sizeof t, "My Call is not an AX.25 call (1-6 letters, digits)");
    else if (hz)
        format(t, sizeof t, "%lu.%03lu MHz: %s", (unsigned long)(hz / 1000000), (unsigned long)(hz / 1000 % 1000),
               bbs_band_text(s->band));
    else
        format(t, sizeof t, "%s", bbs_band_text(s->band));
    lv_label_set_text(a.band, t);
    lv_obj_set_style_text_color(a.band, ui_c(s->call_state ? UI_AMBER : s->allowed ? UI_GREEN : UI_FG), 0);
    lv_label_set_text(a.del_l, a.armed ? "SURE?" : "DEL");
    lv_obj_set_style_text_color(a.del_l, ui_c(a.armed ? UI_AMBER : UI_FG), 0);
}

void bbs_ui_update(void)
{
    uint32_t seq;

    if (!a.root)
        return;
    if (a.armed && xTaskGetTickCount() - a.armed_at > pdMS_TO_TICKS(ARM_MS)) {
        a.armed = 0;
        a.dirty = 1;
    }
    seq = bbs_seq();
    if (seq == a.seq_shown && !a.dirty && xTaskGetTickCount() - a.drawn_at < pdMS_TO_TICKS(DRAW_MS))
        return;
    a.seq_shown = seq;
    a.dirty = 0;
    a.drawn_at = xTaskGetTickCount();
    bbs_snap(&M->snap);
    if (a.first > n_rows() - ROWS)
        a.first = n_rows() - ROWS;
    if (a.first < 0)
        a.first = 0;
    draw_top();
    draw_status();
    if (view == V_HEARD)
        draw_heard();
    else if (view == V_CONN)
        draw_conn();
    else if (view == V_MAIL)
        draw_mail();
    else
        draw_read();
}

void bbs_ui_dial(int steps)
{
    int r;

    if (!a.root || !steps)
        return;
    if (view == V_READ) {
        a.scroll += steps;              /* clockwise: down the text */
        if (a.scroll < 0)
            a.scroll = 0;
    } else if (view == V_MAIL) {
        r = sel_row();
        r = r < 0 ? (steps > 0 ? a.first : a.first + ROWS - 1) : r + steps;
        if (r > M->snap.n_msgs - 1)
            r = M->snap.n_msgs - 1;
        if (r < 0)
            r = 0;
        pick(r);
    } else {
        a.first += steps;               /* clockwise: older lines */
    }
    a.dirty = 1;
}

void bbs_ui_push(void)
{
    if (a.root && view == V_MAIL)
        open_msg();
}

void bbs_ui_closed(void)
{
    a.root = 0;                         /* the BBS's monitor goes on (MON switches it off) */
    vPortFree(M);                       /* the page's copies: nothing reads them now */
    M = 0;
}
