/* SET > Display's settings (display.c): the LCD backlight, automatic from
 * the light sensor or a fixed level, and the screen saver, the backlight
 * off after a time with nothing touched.
 *
 * The logic alone, the same on the radio and in the tests: the page is
 * display_ui.c, which also drives the LCD from these (display_ui_tick). */
#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>
#include "input.h"

#define DISPLAY_AUTO     (-1)           /* display_backlight: from the light sensor */
#define DISPLAY_PWM_MIN  25             /* 0 %: the automatic backlight's darkest */
#define DISPLAY_PWM_MAX  415            /* 100 %: its brightest */
#define DISPLAY_EAT_MS   2000           /* the waking press's release, waited for at most */

/* DISPLAY_AUTO, or 0..100 %; any task writes it, the gui task follows */
extern volatile int display_backlight;
/* the screen saver's time, minutes: 0 OFF, 15, 30 or 60 */
extern volatile int display_saver_min;

/* % (0..100, clamped) to lcd_backlight()'s level, and back */
unsigned display_pwm(int pct);
int display_pct(unsigned pwm);

/* the settings' bytes (settings.h lcd_light, saver_min) into the two
 * above, anything not valid as the default (AUTO, OFF); and back */
void display_load(uint8_t light, uint8_t saver);
uint8_t display_light_code(int backlight);
int display_saver_ok(int min);          /* 1: one of 0, 15, 30, 60 */

/* The screen saver */
struct display_saver {
    uint32_t last;                      /* ms: the last input, or since busy */
    uint8_t dark;                       /* 1: the backlight off */
    uint8_t eat;                        /* 1: the waking press, its release not seen yet */
};
/* An input at @now (ms): 1 when it only wakes the screen, and is to be
 * dropped (with the press, its release and moves too) */
int display_saver_input(struct display_saver *s, const struct input_event *e, uint32_t now);
/* @min (0 OFF), @busy (transmitting: never dark) at @now: 1 dark */
int display_saver_dark(struct display_saver *s, int min, int busy, uint32_t now);

#endif
