/* The CONNECTORS page: see conn_ui.h */
#include <stdint.h>
#include "civ_usb.h"
#include "usb_audio.h"
#include "conn.h"
#include "conn_ui.h"
#include "lib.h"
#include "popup.h"
#include "radio.h"
#include "theme.h"
#include "usb.h"
#include "lang.h"

#define LBL_X   14
#define VAL_X   150
#define ROW_H   24

/* stock's other settings, and why they are not here */
static const uint16_t not_yet[][2] = {
    { STR_CONN_PHONES_LEVEL, STR_CONN_NOT_YET },
    { STR_CONN_EXTERNAL_KEYPAD, STR_CONN_NOT_YET },
};

static struct {
    lv_obj_t *root;
    lv_obj_t *status, *traffic, *af;
    void (*exit)(void);
    int state_shown, route_shown, out_shown;
    uint32_t rx_shown, tx_shown;
} c;

static void on_return(lv_event_t *e)
{
    (void)e;
    if (c.exit)
        c.exit();
}

static lv_obj_t *row(int y, const char *name, uint32_t colour, const char *value)
{
    lv_obj_t *v;

    lv_obj_set_pos(ui_text(c.root, &ui_font_semi_14, colour, name), LBL_X, y + 6);
    v = ui_text(c.root, &ui_font_semi_14, colour == UI_FAINT ? UI_FAINT : UI_FG, value);
    lv_obj_set_pos(v, VAL_X, y + 6);
    return v;
}

void conn_ui_build(lv_obj_t *root, int top, void (*exit)(void))
{
    int y = top + 6;
    lv_obj_t *k;

    c.root = root;
    c.exit = exit;
    c.state_shown = c.route_shown = c.out_shown = -2;
    c.rx_shown = c.tx_shown = 0xFFFFFFFFu;

    row(y, tr(STR_CONN_USB_PORT), UI_DIM, tr(STR_CONN_SERIAL_CONSOLE_CDC_ACM));
    y += ROW_H;
    c.status = row(y, tr(STR_CONN_USB_STATUS), UI_DIM, "");
    y += ROW_H;
    c.traffic = row(y, tr(STR_CONN_USB_TRAFFIC), UI_DIM, "");
    y += ROW_H;
    c.af = row(y, tr(STR_CONN_AF_OUTPUT), UI_DIM, "");
    y += 18;
    lv_obj_set_pos(ui_text(root, &ui_font_semi_12, UI_DIM, tr(STR_CONN_CHOOSE_IT_IN_SET)), VAL_X, y + 6);
    y += 26;
    {                                   /* the CI-V port (civ_usb.h), as it is now */
        uint8_t a;
        uint32_t frames, ng;
        char t[48];

        if (civ_usb_state(&a, &frames, &ng))
            lv_snprintf(t, sizeof t, tr(STR_CONN_CI_V_ON), a);
        else
            lv_snprintf(t, sizeof t, "%s", tr(STR_CONN_CI_V_OFF));
        row(y, tr(STR_CONN_CI_V), UI_DIM, t);
        y += ROW_H;
    }
    {                                   /* USB audio (usb_audio.h), as it is now */
        struct usb_audio_info u;

        usb_audio_get(&u);
        row(y, tr(STR_CONN_USB_AUDIO_MOD), UI_DIM,
            u.on ? tr(STR_CONN_USB_AUDIO_ON) : u.refused ? tr(STR_CONN_USB_AUDIO_NO_ROOM) : tr(STR_CONN_USB_AUDIO_OFF));
        y += ROW_H;
    }
    for (unsigned i = 0; i < sizeof not_yet / sizeof not_yet[0]; i++, y += ROW_H)
        row(y, tr_id(not_yet[i][0]), UI_FAINT, tr_id(not_yet[i][1]));

    k = ui_box(root, LV_HOR_RES - 10 - UI_POPUP_RETURN_W, LV_VER_RES - 23 - UI_POPUP_RETURN_H - 6,
               UI_POPUP_RETURN_W, UI_POPUP_RETURN_H);
    ui_tile_style(k, UI_TILE_NORMAL);
    lv_obj_set_style_bg_color(k, ui_c(UI_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, on_return, LV_EVENT_CLICKED, 0);
    ui_return_icon(k);
    conn_ui_update();
}

void conn_ui_update(void)
{
    enum usb_state st = usb_state();
    const struct usb_stats *u = usb_stats();
    int route = radio_audio_route(), out = radio_audio_out;
    char t[48];

    if (!c.root)
        return;
    if ((int)st != c.state_shown) {
        c.state_shown = (int)st;
        lv_label_set_text(c.status, usb_state_name(st));
    }
    if (u->rx != c.rx_shown || u->tx != c.tx_shown) {
        c.rx_shown = u->rx;
        c.tx_shown = u->tx;
        conn_traffic(t, sizeof t, u->rx, u->tx);
        lv_label_set_text(c.traffic, t);
    }
    if (route != c.route_shown || out != c.out_shown) {
        c.route_shown = route;
        c.out_shown = out;
        conn_af(t, sizeof t, route, out);
        lv_label_set_text(c.af, t);
    }
}

void conn_ui_closed(void)
{
    c.root = 0;
}
