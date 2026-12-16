/* SET > Display's settings: see display.h */
#include "display.h"

volatile int display_backlight = DISPLAY_AUTO;
volatile int display_saver_min;

unsigned display_pwm(int pct)
{
    if (pct < 0)
        pct = 0;
    if (pct > 100)
        pct = 100;
    return DISPLAY_PWM_MIN + ((DISPLAY_PWM_MAX - DISPLAY_PWM_MIN) * (unsigned)pct + 50) / 100;
}

int display_pct(unsigned pwm)
{
    if (pwm <= DISPLAY_PWM_MIN)
        return 0;
    if (pwm >= DISPLAY_PWM_MAX)
        return 100;
    return (int)(((pwm - DISPLAY_PWM_MIN) * 100 + (DISPLAY_PWM_MAX - DISPLAY_PWM_MIN) / 2) /
                 (DISPLAY_PWM_MAX - DISPLAY_PWM_MIN));
}

int display_saver_ok(int min)
{
    return min == 0 || min == 15 || min == 30 || min == 60;
}

/* light: 0 AUTO, else % + 1 */
void display_load(uint8_t light, uint8_t saver)
{
    display_backlight = light >= 1 && light <= 101 ? light - 1 : DISPLAY_AUTO;
    display_saver_min = display_saver_ok(saver) ? saver : 0;
}

uint8_t display_light_code(int backlight)
{
    if (backlight < 0)
        return 0;
    return (uint8_t)((backlight > 100 ? 100 : backlight) + 1);
}

/* a key or the panel pressed; released */
static int pressed(const struct input_event *e)
{
    return (e->type == INPUT_KEY && e->value) || (e->type == INPUT_TOUCH && e->id == TOUCH_DOWN);
}

static int released(const struct input_event *e)
{
    return (e->type == INPUT_KEY && !e->value) || (e->type == INPUT_TOUCH && e->id == TOUCH_UP);
}

int display_saver_input(struct display_saver *s, const struct input_event *e, uint32_t now)
{
    if (s->eat && now - s->last > DISPLAY_EAT_MS)
        s->eat = 0;                     /* its release lost: not waited for longer */
    s->last = now;
    if (s->eat) {
        if (released(e))
            s->eat = 0;
        return 1;
    }
    if (!s->dark)
        return 0;
    s->dark = 0;
    s->eat = (uint8_t)pressed(e);
    return 1;
}

int display_saver_dark(struct display_saver *s, int min, int busy, uint32_t now)
{
    if (!min || busy) {
        s->last = now;
        s->dark = 0;
        return 0;
    }
    if (!s->dark && now - s->last >= (uint32_t)min * 60000u)
        s->dark = 1;
    return s->dark;
}
