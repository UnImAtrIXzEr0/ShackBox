/* The BLUETOOTH page: see bt_ui.h */
#include <string.h>
#include "bt.h"
#include "bt_ui.h"
#include "lib.h"
#include "menu_ui.h"
#include "popup.h"
#include "radio.h"
#include "settings.h"
#include "theme.h"

#define LBL_X   14
#define VAL_X   120
#define ROW_H   30
#define DEVS    3                       /* rows for the paired list */
#define DEV_H   26

static const char *const outs[4] = { "AUTO", "SPK", "HEADSET", "BOTH" };

static struct {
    lv_obj_t *root;
    int top;
    lv_obj_t *k_on[2], *k_out[4], *status, *dev[DEVS], *dev_name[DEVS], *dev_kind[DEVS], *list_title;
    int first;                          /* the paired device on the first row */
    void (*exit)(void);
    char status_shown[64];
    int on_shown, out_shown, paired_shown;
    uint8_t addr_shown[6];
} b;

static void on_return(lv_event_t *e)
{
    (void)e;
    if (b.exit)
        b.exit();
}

static lv_obj_t *key(int x, int y, int w, int h, lv_event_cb_t cb, intptr_t id, const char *name)
{
    lv_obj_t *k = ui_box(b.root, x, y, w, h);

    ui_tile_style(k, UI_TILE_NORMAL);
    lv_obj_set_style_bg_color(k, ui_c(0x34445C), LV_STATE_PRESSED);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, (void *)id);
    if (name)
        lv_obj_center(ui_text(k, &ui_font_semi_14, UI_FG, name));
    return k;
}

static void on_power(lv_event_t *e)
{
    int on = (int)(intptr_t)lv_event_get_user_data(e);
    struct settings s;

    settings_get(&s);
    if (s.bt_off == !on)
        return;
    s.bt_off = (uint8_t)!on;
    settings_set(&s);
    if (on)
        bt_start();
    else
        bt_stop();
}

static void on_out(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    struct settings s;

    settings_get(&s);
    s.bt_out = (uint8_t)i;
    settings_set(&s);
    radio_audio_out = i;
}

/* a paired headset touched: the one to connect, from the module's restart */
static void on_dev(lv_event_t *e)
{
    int i = b.first + (int)(intptr_t)lv_event_get_user_data(e);
    struct settings s;
    char t[56];
    const char *name;

    if (i >= bt.paired)
        return;                         /* its row is hidden */
    name = bt.dev[i].name[0] ? bt.dev[i].name : "the headset";
    if (!BT_IS_HEADSET(&bt.dev[i])) {
        menu_ui_note("Not a headset: nothing to connect");
        return;
    }
    if (!memcmp(bt.dev[i].addr, bt.addr, 6) && bt.connected) {
        lv_snprintf(t, sizeof t, "Connected already:\n%s", name);
        menu_ui_note(t);
        return;
    }
    settings_get(&s);
    memcpy(s.bt_addr, bt.dev[i].addr, 6);
    settings_set(&s);
    memcpy(bt_prefer, bt.dev[i].addr, 6);
    if (s.bt_off) {                     /* kept: connected at the next ON */
        lv_snprintf(t, sizeof t, "%s picked:\nBluetooth is OFF", name);
        menu_ui_note(t);
        return;
    }
    bt_start();                         /* off and on: it connects the new one */
    lv_snprintf(t, sizeof t, "Connecting %s...", name);
    menu_ui_note(t);
}

/* the pairing line touched: what there is instead */
static void on_pairing(lv_event_t *e)
{
    (void)e;
    menu_ui_note("Pairing: not yet\n(pair in stock firmware)");
}

/* the first paired device shown, within the list */
static int first_ok(int first)
{
    int last = bt.paired - DEVS;

    if (first > last)
        first = last;
    return first < 0 ? 0 : first;
}

void bt_ui_dial(int steps)
{
    if (!b.root)
        return;
    b.first = first_ok(b.first + steps);
    b.paired_shown = -1;                /* the rows again */
}

static lv_obj_t *label(int y, const char *name)
{
    lv_obj_t *l = ui_text(b.root, &ui_font_semi_14, UI_DIM, name);

    lv_obj_set_pos(l, LBL_X, y + 6);
    return l;
}

void bt_ui_build(lv_obj_t *root, int top, void (*exit)(void))
{
    int y = top + 6;

    memset(&b, 0, sizeof b);
    b.root = root;
    b.top = top;
    b.exit = exit;
    b.on_shown = b.out_shown = b.paired_shown = -1;
    label(y, "Bluetooth");
    b.k_on[0] = key(VAL_X, y, 64, 26, on_power, 0, "OFF");
    b.k_on[1] = key(VAL_X + 70, y, 64, 26, on_power, 1, "ON");
    y += ROW_H;
    label(y, "Status");
    b.status = ui_text(root, &ui_font_bold_16, UI_FG, "");
    lv_obj_set_pos(b.status, VAL_X, y + 5);
    y += ROW_H;
    label(y, "AF Output");
    for (int i = 0; i < 4; i++)
        b.k_out[i] = key(VAL_X + i * 82, y, 78, 26, on_out, i, outs[i]);
    y += ROW_H + 2;
    b.list_title = ui_text(root, &ui_font_semi_14, UI_DIM, "Paired (touch the headset to use)");
    lv_obj_set_pos(b.list_title, LBL_X, y);
    y += 20;
    for (int i = 0; i < DEVS; i++) {
        lv_obj_t *r = ui_box(root, LBL_X, y + i * DEV_H, 300, DEV_H - 2);

        lv_obj_set_style_bg_color(r, ui_c(0x0E6A80), 0);
        lv_obj_set_style_radius(r, 4, 0);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(r, on_dev, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        b.dev[i] = r;
        b.dev_name[i] = ui_text(r, &ui_font_bold_16, UI_FG, "");
        lv_obj_align(b.dev_name[i], LV_ALIGN_LEFT_MID, 8, 0);
        b.dev_kind[i] = ui_text(r, &ui_font_semi_14, UI_DIM, "");
        lv_obj_align(b.dev_kind[i], LV_ALIGN_RIGHT_MID, -8, 0);
    }
    y += DEVS * DEV_H + 2;
    {
        lv_obj_t *l = ui_text(root, &ui_font_semi_12, UI_DIM, "New devices: pair them in stock firmware for now");

        lv_obj_set_pos(l, LBL_X, y);
        lv_obj_add_flag(l, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(l, 6);
        lv_obj_add_event_cb(l, on_pairing, LV_EVENT_CLICKED, 0);
    }
    ui_return_icon(key(LV_HOR_RES - 10 - UI_POPUP_RETURN_W, LV_VER_RES - 23 - UI_POPUP_RETURN_H - 6,
                       UI_POPUP_RETURN_W, UI_POPUP_RETURN_H, on_return, 0, 0));
}

static void pick_style(lv_obj_t *k, int on)
{
    lv_obj_set_style_bg_color(k, ui_c(on ? 0x0E6A80 : 0x1C2533), 0);
}

static const char *name_of(const uint8_t *addr)
{
    for (int i = 0; i < bt.paired; i++)
        if (!memcmp(bt.dev[i].addr, addr, 6))
            return bt.dev[i].name[0] ? bt.dev[i].name : "the headset";
    return "the headset";
}

void bt_ui_update(void)
{
    struct settings s;
    char t[64];

    if (!b.root)
        return;
    settings_get(&s);
    if (b.on_shown != !s.bt_off) {
        b.on_shown = !s.bt_off;
        pick_style(b.k_on[0], s.bt_off);
        pick_style(b.k_on[1], !s.bt_off);
    }
    if (b.out_shown != radio_audio_out) {
        b.out_shown = radio_audio_out;
        for (int i = 0; i < 4; i++)
            pick_style(b.k_out[i], i == radio_audio_out);
    }
    if (s.bt_off || !bt.on)
        lv_snprintf(t, sizeof t, "Off");
    else if (!bt.booted)
        lv_snprintf(t, sizeof t, "Starting...");
    else if (bt.connected)
        lv_snprintf(t, sizeof t, "Connected: %s%s", name_of(bt.addr), bt.audio ? ", audio on" : "");
    else if (bt.paired)
        lv_snprintf(t, sizeof t, "Looking for %s", name_of(bt.addr));
    else
        lv_snprintf(t, sizeof t, "Nothing paired");
    if (strcmp(t, b.status_shown)) {
        strcpy(b.status_shown, t);
        lv_label_set_text(b.status, t);
    }
    if (b.paired_shown != bt.paired || memcmp(b.addr_shown, bt.addr, 6)) {
        b.paired_shown = bt.paired;
        memcpy(b.addr_shown, bt.addr, 6);
        b.first = first_ok(b.first);
        if (bt.paired > DEVS)
            lv_snprintf(t, sizeof t, "Paired %d-%d of %d (MAIN dial: more)", b.first + 1, b.first + DEVS,
                        bt.paired);
        else
            lv_snprintf(t, sizeof t, "Paired (touch the headset to use)");
        lv_label_set_text(b.list_title, t);
        for (int r = 0; r < DEVS; r++) {
            int i = b.first + r;

            if (i >= bt.paired) {
                lv_obj_add_flag(b.dev[r], LV_OBJ_FLAG_HIDDEN);
                continue;
            }
            lv_obj_clear_flag(b.dev[r], LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(b.dev_name[r], bt.dev[i].name[0] ? bt.dev[i].name : "(no name)");
            lv_label_set_text(b.dev_kind[r], BT_IS_HEADSET(&bt.dev[i]) ? "headset" : "data");
            lv_obj_set_style_bg_opa(b.dev[r], !memcmp(bt.dev[i].addr, bt.addr, 6) ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        }
    }
}

void bt_ui_closed(void)
{
    b.root = 0;
}
