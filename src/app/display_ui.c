/* The DISPLAY page and the backlight it sets: see display_ui.h */
#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"
#include "display.h"
#include "display_ui.h"
#include "lcd.h"
#include "lib.h"
#include "menu_ui.h"
#include "popup.h"
#include "radio.h"
#include "settings.h"
#include "theme.h"
#include "lang.h"

#define LBL_X   14
#define VAL_X   150
#define ROW_H   34
#define KEY_H   28
#define STEP    10                      /* %, a touch of - or + */

static const int savers[4] = { 0, 15, 30, 60 };
static const uint16_t saver_names[4] = { STR_DISP_OFF, STR_DISP_15MIN, STR_DISP_30MIN, STR_DISP_60MIN };
static const uint16_t not_yet[] = { STR_DISP_DISPLAY_TYPE, STR_DISP_METER_PEAK_HOLD, STR_DISP_OPENING_MSG };

enum { K_AUTO, K_DOWN, K_UP };

static struct {
    lv_obj_t *root;
    lv_obj_t *k_auto, *k_saver[4], *k_splash[2], *value, *now;
    void (*exit)(void);
    int light_shown, saver_shown, splash_shown;
    unsigned pwm_shown, sensor_shown;
} d;

/* ------------------------------------------------------- the backlight */

static struct display_saver saver;
static int auto_lit = 1;                /* lcd_on() started the automatic backlight */

static uint32_t now_ms(void)
{
    return (uint32_t)xTaskGetTickCount() * portTICK_PERIOD_MS;
}

void display_ui_tick(void)
{
    int light = display_backlight;

    if (display_saver_dark(&saver, display_saver_min, radio_tx.on, now_ms())) {
        if (lcd_backlight_level())
            lcd_backlight(0);
        auto_lit = 0;
        return;
    }
    if (light == DISPLAY_AUTO) {
        lcd_auto_backlight(!auto_lit);  /* back to it: from the light as it is now */
        auto_lit = 1;
    } else {
        unsigned pwm = display_pwm(light);

        if (lcd_backlight_level() != pwm)
            lcd_backlight(pwm);
        auto_lit = 0;
    }
}

int display_ui_input(const struct input_event *e)
{
    return display_saver_input(&saver, e, now_ms());
}

/* ------------------------------------------------------------ the page */

static void save(void)
{
    struct settings s;

    settings_get(&s);
    s.lcd_light = display_light_code(display_backlight);
    s.saver_min = (uint8_t)display_saver_min;
    settings_set(&s);
}

static void on_return(lv_event_t *e)
{
    (void)e;
    if (d.exit)
        d.exit();
}

static void on_light(lv_event_t *e)
{
    int k = (int)(intptr_t)lv_event_get_user_data(e), pct = display_backlight;

    if (k == K_AUTO) {
        display_backlight = DISPLAY_AUTO;
    } else {
        if (pct < 0)                    /* from AUTO: from where it is, to the step */
            pct = (display_pct(lcd_backlight_level()) + STEP / 2) / STEP * STEP;
        else
            pct += k == K_UP ? STEP : -STEP;
        if (display_backlight >= 0 && (pct < 0 || pct > 100)) {
            menu_ui_note(pct > 100 ? tr(STR_DISP_BACKLIGHT_AT_100) : tr(STR_DISP_BACKLIGHT_AT_0));
            return;
        }
        display_backlight = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    }
    save();
}

/* the start screen (app/splash.h): ON 0, OFF 1, kept in the settings
 * only (it is read at the next start) */
static void on_splash(lv_event_t *e)
{
    struct settings s;

    settings_get(&s);
    s.splash_off = (uint8_t)(intptr_t)lv_event_get_user_data(e);
    settings_set(&s);
}

static void on_saver(lv_event_t *e)
{
    display_saver_min = savers[(int)(intptr_t)lv_event_get_user_data(e)];
    save();
}

static lv_obj_t *key(int x, int y, int w, int h, lv_event_cb_t cb, intptr_t id, const char *name)
{
    lv_obj_t *k = ui_box(d.root, x, y, w, h);

    ui_tile_style(k, UI_TILE_NORMAL);
    lv_obj_set_style_bg_color(k, ui_c(UI_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, (void *)id);
    if (name)
        lv_obj_center(ui_text(k, &ui_font_semi_14, UI_FG, name));
    return k;
}

static void label(int y, const char *name, uint32_t colour)
{
    lv_obj_set_pos(ui_text(d.root, &ui_font_semi_14, colour, name), LBL_X, y + 6);
}

void display_ui_build(lv_obj_t *root, int top, void (*exit)(void))
{
    int y = top + 6;
    lv_obj_t *box;

    d.root = root;
    d.exit = exit;
    d.light_shown = d.saver_shown = d.splash_shown = -2;
    d.pwm_shown = d.sensor_shown = ~0u;

    label(y, tr(STR_DISP_LCD_BACKLIGHT), UI_DIM);
    d.k_auto = key(VAL_X, y, 72, KEY_H, on_light, K_AUTO, tr(STR_DISP_AUTO));
    key(VAL_X + 80, y, 48, KEY_H, on_light, K_DOWN, "-");
    box = ui_box(root, VAL_X + 132, y, 70, KEY_H);
    d.value = ui_text(box, &ui_font_bold_16, UI_FG, "");
    lv_obj_center(d.value);
    key(VAL_X + 206, y, 48, KEY_H, on_light, K_UP, "+");
    y += ROW_H;

    label(y, tr(STR_DISP_SCREEN_SAVER), UI_DIM);
    for (int i = 0; i < 4; i++)
        d.k_saver[i] = key(VAL_X + i * 80, y, 74, KEY_H, on_saver, i, tr_id(saver_names[i]));
    y += ROW_H;

    label(y, tr(STR_DISP_START_SCREEN), UI_DIM);   /* SPLASH.BMP at start-up */
    d.k_splash[0] = key(VAL_X, y, 74, KEY_H, on_splash, 0, tr(STR_DISP_ON));
    d.k_splash[1] = key(VAL_X + 80, y, 74, KEY_H, on_splash, 1, tr(STR_DISP_OFF));
    y += ROW_H;

    for (unsigned i = 0; i < sizeof not_yet / sizeof not_yet[0]; i++, y += 26) {
        label(y, tr_id(not_yet[i]), UI_FAINT);
        lv_obj_set_pos(ui_text(root, &ui_font_semi_14, UI_FAINT, tr(STR_DISP_NOT_YET)), VAL_X, y + 6);
    }
    d.now = ui_text(root, &ui_font_semi_12, UI_DIM, "");
    lv_obj_set_pos(d.now, LBL_X, y + 12);

    ui_return_icon(key(LV_HOR_RES - 10 - UI_POPUP_RETURN_W, LV_VER_RES - 23 - UI_POPUP_RETURN_H - 6,
                       UI_POPUP_RETURN_W, UI_POPUP_RETURN_H, on_return, 0, 0));
    display_ui_update();
}

static void pick_style(lv_obj_t *k, int on)
{
    lv_obj_set_style_bg_color(k, ui_c(on ? UI_SELECT : UI_UNSEL), 0);
}

void display_ui_update(void)
{
    int light = display_backlight, min = display_saver_min;
    unsigned pwm = lcd_backlight_level(), sensor = lcd_light();
    char t[48];

    if (!d.root)
        return;
    if (light != d.light_shown || (light < 0 && pwm != d.pwm_shown)) {
        d.light_shown = light;
        pick_style(d.k_auto, light < 0);
        format(t, sizeof t, "%d%%", light < 0 ? display_pct(pwm) : light);
        lv_label_set_text(d.value, t);
        lv_obj_set_style_text_color(d.value, ui_c(light < 0 ? UI_DIM : UI_FG), 0);
    }
    if (min != d.saver_shown) {
        d.saver_shown = min;
        for (int i = 0; i < 4; i++)
            pick_style(d.k_saver[i], savers[i] == min);
    }
    {
        struct settings s;

        settings_get(&s);
        if (!!s.splash_off != d.splash_shown) {
            d.splash_shown = !!s.splash_off;
            pick_style(d.k_splash[0], !s.splash_off);
            pick_style(d.k_splash[1], s.splash_off);
        }
    }
    /* the sensor's reading wanders by a count or two: shown in steps of 8 */
    if (pwm != d.pwm_shown || sensor / 8 != d.sensor_shown / 8) {
        d.pwm_shown = pwm;
        d.sensor_shown = sensor;
        format(t, sizeof t, tr(STR_DISP_NOW_PWM_LIGHT_SENSOR), display_pct(pwm), pwm, sensor);
        lv_label_set_text(d.now, t);
    }
}

void display_ui_closed(void)
{
    d.root = 0;
}
