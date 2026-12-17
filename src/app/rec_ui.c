/* The RECORD page: see rec_ui.h */
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "menu_ui.h"
#include "popup.h"
#include "rec.h"
#include "rec_ui.h"
#include "sd_text.h"
#include "theme.h"
#include "sd_paths.h"
#include "lang.h"

#define KEYS_X   (LV_HOR_RES - 70)
#define ROWS     5
#define ROW_Y    106
#define ROW_H    26
#define LIST_W   (KEYS_X - 6)
#define SEL_BG   0x0E6A80               /* the row picked, as MEMORY's */
#define CONFIRM_MS 3000

static struct {
    lv_obj_t *root, *state, *name, *elapsed, *size, *free, *note;
    lv_obj_t *rec_key, *rec_text, *del_text;
    lv_obj_t *row[ROWS], *row_name[ROWS], *row_len[ROWS], *row_size[ROWS];
    void (*exit)(void);
    int sel, top;                       /* the recording picked; the first row shown */
    unsigned list_seq;
    char del_name[13];                  /* DELETE pressed once on it */
    TickType_t del_at;
    struct rec_status s;
    char note_shown[64];
} r;

static int count(void)
{
    return r.s.n;
}

static void pick(int i)
{
    if (i >= count())
        i = count() - 1;
    if (i < 0)
        i = 0;
    r.sel = i;
    if (r.sel < r.top)
        r.top = r.sel;
    if (r.sel >= r.top + ROWS)
        r.top = r.sel - ROWS + 1;
}

static void on_rec(lv_event_t *e)
{
    (void)e;
    if (r.s.recording)
        rec_ask(REC_STOP, 0);
    else if (!r.s.open)
        menu_ui_note(tr(STR_REC_RECORD_NO_CARD));
    else if (r.s.counted < 100)
        menu_ui_note(tr(STR_REC_RECORD_COUNTING_FREE_SPACE));
    else
        rec_ask(REC_START, 0);
}

static void on_delete(lv_event_t *e)
{
    struct rec_file f;
    TickType_t now = xTaskGetTickCount();

    (void)e;
    if (rec_list(r.sel, &f)) {
        menu_ui_note(tr(STR_REC_RECORD_NOTHING_TO_DELETE));
        return;
    }
    if (r.s.recording && !strcmp(f.name, r.s.name)) {
        menu_ui_note(tr(STR_REC_RECORD_STOP_IT_FIRST));
        return;
    }
    if (r.del_name[0] && !strcmp(f.name, r.del_name) && now - r.del_at < pdMS_TO_TICKS(CONFIRM_MS)) {
        rec_ask(REC_DELETE, f.name);
        r.del_name[0] = 0;
        return;
    }
    memcpy(r.del_name, f.name, sizeof r.del_name);     /* the first press: asked again */
    r.del_at = now;
}

static void on_up(lv_event_t *e)
{
    (void)e;
    pick(r.sel - 1);
}

static void on_down(lv_event_t *e)
{
    (void)e;
    pick(r.sel + 1);
}

static void on_row(lv_event_t *e)
{
    pick(r.top + (int)(intptr_t)lv_event_get_user_data(e));
}

static void on_return(lv_event_t *e)
{
    (void)e;
    if (r.exit)
        r.exit();
}

static lv_obj_t *key(int y, int h, lv_event_cb_t cb)
{
    lv_obj_t *k = ui_box(r.root, KEYS_X, y, 64, h);

    ui_tile_style(k, UI_TILE_NORMAL);
    lv_obj_set_style_bg_color(k, ui_c(0x34445C), LV_STATE_PRESSED);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, 0);
    return k;
}

void rec_ui_build(lv_obj_t *root, int top, void (*exit)(void))
{
    lv_obj_t *k;

    (void)top;
    memset(&r, 0, sizeof r);
    r.root = root;
    r.exit = exit;
    r.list_seq = (unsigned)-1;
    r.state = ui_text(root, &ui_font_bold_18, UI_DIM, "");
    lv_obj_set_pos(r.state, 8, 26);
    r.name = ui_text(root, &ui_font_bold_16, UI_FG, "");
    lv_obj_set_pos(r.name, 124, 28);
    r.elapsed = ui_text(root, &ui_font_bold_28, UI_FG, "");
    lv_obj_set_pos(r.elapsed, 8, 50);
    r.size = ui_text(root, &ui_font_semi_14, UI_FG, "");
    lv_obj_set_pos(r.size, 140, 52);
    r.free = ui_text(root, &ui_font_semi_14, UI_DIM, "");
    lv_obj_set_pos(r.free, 140, 70);
    r.note = ui_text(root, &ui_font_semi_12, UI_DIM, "");
    lv_obj_set_pos(r.note, 8, 88);
    for (int i = 0; i < ROWS; i++) {
        lv_obj_t *b = ui_box(root, 0, ROW_Y + i * ROW_H, LIST_W, ROW_H);

        lv_obj_set_style_border_side(b, LV_BORDER_SIDE_TOP, 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_border_color(b, ui_c(UI_EDGE), 0);
        lv_obj_set_style_bg_color(b, ui_c(SEL_BG), 0);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(b, on_row, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        r.row[i] = b;
        r.row_name[i] = ui_text(b, &ui_font_bold_16, UI_FG, "");
        lv_obj_align(r.row_name[i], LV_ALIGN_LEFT_MID, 8, 0);
        r.row_len[i] = ui_text(b, &ui_font_semi_14, UI_CYAN, "");
        lv_obj_align(r.row_len[i], LV_ALIGN_RIGHT_MID, -130, 0);
        r.row_size[i] = ui_text(b, &ui_font_semi_14, UI_DIM, "");
        lv_obj_align(r.row_size[i], LV_ALIGN_RIGHT_MID, -8, 0);
    }
    r.rec_key = key(24, 48, on_rec);
    r.rec_text = ui_text(r.rec_key, &ui_font_bold_18, UI_RED, tr(STR_REC_REC));
    lv_obj_center(r.rec_text);
    k = key(78, 40, on_delete);
    r.del_text = ui_text(k, &ui_font_bold_16, UI_FG, tr(STR_REC_DELETE));
    lv_obj_center(r.del_text);
    k = key(124, 36, on_up);
    lv_obj_center(ui_text(k, &ui_font_bold_28, UI_FG, "\xE2\x96\xB2"));
    k = key(166, 36, on_down);
    lv_obj_center(ui_text(k, &ui_font_bold_28, UI_FG, "\xE2\x96\xBC"));
    ui_return_icon(key(208, UI_POPUP_RETURN_H, on_return));
    rec_ask(REC_LOOK, 0);               /* the list, and the free space counted */
}

static void set_text(lv_obj_t *o, const char *t)
{
    if (strcmp(lv_label_get_text(o), t))
        lv_label_set_text(o, t);
}

static void rows(void)
{
    char t[24];

    for (int i = 0; i < ROWS; i++) {
        struct rec_file f;
        int at = r.top + i;

        if (rec_list(at, &f)) {
            set_text(r.row_name[i], at == 0 && i == 0 && r.s.looked ? tr(STR_REC_NO_RECORDINGS_YET) : "");
            lv_obj_set_style_text_color(r.row_name[i], ui_c(UI_DIM), 0);
            set_text(r.row_len[i], "");
            set_text(r.row_size[i], "");
            lv_obj_set_style_bg_opa(r.row[i], LV_OPA_TRANSP, 0);
            continue;
        }
        set_text(r.row_name[i], f.name);
        lv_obj_set_style_text_color(r.row_name[i], ui_c(UI_FG), 0);
        if (r.s.recording && !strcmp(f.name, r.s.name)) {
            set_text(r.row_len[i], tr(STR_REC_RECORDING));
            set_text(r.row_size[i], "");
        } else {
            rec_time(t, sizeof t, f.seconds);
            set_text(r.row_len[i], t);
            sd_text_bytes(t, sizeof t, f.bytes);
            set_text(r.row_size[i], t);
        }
        lv_obj_set_style_bg_opa(r.row[i], at == r.sel ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
}

void rec_ui_update(void)
{
    char t[64], u[24];
    int confirm;

    if (!r.root)
        return;
    rec_status(&r.s);
    if (r.s.list_seq != r.list_seq) {   /* the list changed: the pick kept in range */
        r.list_seq = r.s.list_seq;
        pick(r.sel);
    }
    if (r.s.recording) {
        set_text(r.state, tr(STR_REC_RECORDING_2));
        lv_obj_set_style_text_color(r.state, ui_c(UI_RED), 0);
    } else {
        set_text(r.state, r.s.open ? tr(STR_REC_STOPPED) : tr(STR_REC_NO_CARD));
        lv_obj_set_style_text_color(r.state, ui_c(UI_DIM), 0);
    }
    set_text(r.name, r.s.recording ? r.s.name : "");
    rec_time(t, sizeof t, r.s.recording ? rec_seconds(r.s.bytes, REC_RATE) : 0);
    set_text(r.elapsed, t);
    sd_text_bytes(u, sizeof u, r.s.recording ? r.s.bytes + REC_HEADER : 0);
    lv_snprintf(t, sizeof t, tr(STR_REC_SIZE), u, r.s.lost ? tr(STR_REC_SAMPLES_LOST) : "");
    set_text(r.size, t);
    if (!r.s.open)
        lv_snprintf(t, sizeof t, tr(STR_REC_FREE_NO_CARD));
    else if (r.s.counted < 100)
        lv_snprintf(t, sizeof t, tr(STR_REC_FREE_COUNTING), r.s.counted);
    else {
        sd_text_kb(u, sizeof u, r.s.free_kb);
        lv_snprintf(t, sizeof t, tr(STR_REC_FREE), u);
        rec_time(u, sizeof u, (uint32_t)((uint64_t)r.s.free_kb * 1024 / (REC_RATE * 2)));
        lv_snprintf(t + strlen(t), (int)(sizeof t - strlen(t)), tr(STR_REC_AT_16_KHZ), u);
    }
    set_text(r.free, t);
    confirm = r.del_name[0] && xTaskGetTickCount() - r.del_at < pdMS_TO_TICKS(CONFIRM_MS);
    if (!confirm)
        r.del_name[0] = 0;
    if (confirm)
        lv_snprintf(t, sizeof t, tr(STR_REC_DELETE_AGAIN_TO_DELETE), r.del_name);
    else if (r.s.note[0])
        lv_snprintf(t, sizeof t, "%s", r.s.note);
    else {
        char where[24];

        sdp_path(SDP_RECORD, SDP_AT_WRITE, where, sizeof where);
        lv_snprintf(t, sizeof t, "16 kHz mono WAV in %s. Playback: not yet", where);
    }
    if (strcmp(t, r.note_shown)) {
        strcpy(r.note_shown, t);
        lv_label_set_text(r.note, t);
        lv_obj_set_style_text_color(r.note, ui_c(confirm ? UI_AMBER : r.s.error ? UI_RED : UI_DIM), 0);
    }
    set_text(r.rec_text, r.s.recording ? tr(STR_REC_STOP) : tr(STR_REC_REC));
    lv_obj_set_style_text_color(r.rec_text, ui_c(r.s.recording ? UI_FG : r.s.open && r.s.counted >= 100
                                                 ? UI_RED : UI_FAINT), 0);
    lv_obj_set_style_text_color(r.del_text, ui_c(confirm ? UI_AMBER : count() ? UI_FG : UI_FAINT), 0);
    rows();
}

void rec_ui_dial(int steps)
{
    pick(r.sel + steps);
}

void rec_ui_closed(void)
{
    r.root = 0;
}
