/* display.c: the backlight's % and the settings' bytes, the screen saver */
#include "host.h"
#include "../app/display.c"

static struct input_event ev(int type, int id, int value)
{
    struct input_event e = { (uint8_t)type, (uint8_t)id, (int16_t)value, 0, 0 };

    return e;
}

static void levels(void)
{
    CHECK_EQ(display_pwm(0), DISPLAY_PWM_MIN);
    CHECK_EQ(display_pwm(100), DISPLAY_PWM_MAX);
    CHECK_EQ(display_pwm(-5), DISPLAY_PWM_MIN);
    CHECK_EQ(display_pwm(250), DISPLAY_PWM_MAX);
    CHECK_EQ(display_pwm(50), 220);
    CHECK_EQ(display_pct(0), 0);
    CHECK_EQ(display_pct(416), 100);
    for (int p = 0; p <= 100; p++)
        CHECK_EQ(display_pct(display_pwm(p)), p);
    for (int p = 1; p <= 100; p++)
        CHECK(display_pwm(p) > display_pwm(p - 1));
}

static void codes(void)
{
    display_load(0, 0);
    CHECK_EQ(display_backlight, DISPLAY_AUTO);
    CHECK_EQ(display_saver_min, 0);
    display_load(1, 15);
    CHECK_EQ(display_backlight, 0);
    CHECK_EQ(display_saver_min, 15);
    display_load(101, 60);
    CHECK_EQ(display_backlight, 100);
    CHECK_EQ(display_saver_min, 60);
    display_load(102, 20);              /* not valid: the defaults */
    CHECK_EQ(display_backlight, DISPLAY_AUTO);
    CHECK_EQ(display_saver_min, 0);
    display_load(255, 255);
    CHECK_EQ(display_backlight, DISPLAY_AUTO);
    CHECK_EQ(display_saver_min, 0);
    CHECK_EQ(display_light_code(DISPLAY_AUTO), 0);
    CHECK_EQ(display_light_code(0), 1);
    CHECK_EQ(display_light_code(70), 71);
    CHECK_EQ(display_light_code(120), 101);
    for (int p = -1; p <= 100; p++) {
        display_load(display_light_code(p), 30);
        CHECK_EQ(display_backlight, p);
    }
    CHECK(display_saver_ok(30));
    CHECK(!display_saver_ok(5));
}

static void saver(void)
{
    struct display_saver s = { 0, 0, 0 };
    struct input_event down = ev(INPUT_TOUCH, TOUCH_DOWN, 0), move = ev(INPUT_TOUCH, TOUCH_MOVE, 0),
                       up = ev(INPUT_TOUCH, TOUCH_UP, 0), kdown = ev(INPUT_KEY, 3, 1),
                       kup = ev(INPUT_KEY, 3, 0), dial = ev(INPUT_DIAL, 0, 2);
    uint32_t t = 1000;

    /* OFF: never dark */
    CHECK(!display_saver_dark(&s, 0, 0, t + 3600000u));
    t += 3600000u;
    /* 15 min with nothing */
    CHECK(!display_saver_dark(&s, 15, 0, t + 15 * 60000u - 1));
    CHECK(display_saver_dark(&s, 15, 0, t + 15 * 60000u));
    t += 15 * 60000u;
    /* a touch wakes it, and its moves and release are dropped too */
    CHECK_EQ(display_saver_input(&s, &down, t + 10), 1);
    CHECK(!display_saver_dark(&s, 15, 0, t + 20));
    CHECK_EQ(display_saver_input(&s, &move, t + 30), 1);
    CHECK_EQ(display_saver_input(&s, &up, t + 40), 1);
    CHECK_EQ(display_saver_input(&s, &down, t + 50), 0);       /* then a touch is a touch */
    CHECK_EQ(display_saver_input(&s, &up, t + 60), 0);
    t += 60;
    /* input keeps it lit */
    CHECK(!display_saver_dark(&s, 15, 0, t + 15 * 60000u - 1));
    CHECK_EQ(display_saver_input(&s, &dial, t + 10 * 60000u), 0);
    t += 10 * 60000u;
    CHECK(!display_saver_dark(&s, 15, 0, t + 15 * 60000u - 1));
    CHECK(display_saver_dark(&s, 15, 0, t + 15 * 60000u));
    t += 15 * 60000u;
    /* a dial step wakes it, dropped, nothing waited for */
    CHECK_EQ(display_saver_input(&s, &dial, t), 1);
    CHECK_EQ(display_saver_input(&s, &dial, t + 1), 0);
    /* transmitting: lit, and the time starts again after it */
    CHECK(!display_saver_dark(&s, 15, 1, t + 60 * 60000u));
    t += 60 * 60000u;
    CHECK(!display_saver_dark(&s, 15, 0, t + 15 * 60000u - 1));
    CHECK(display_saver_dark(&s, 15, 0, t + 15 * 60000u));
    t += 15 * 60000u;
    /* a key wakes it; its release dropped; a lost release not waited for long */
    CHECK_EQ(display_saver_input(&s, &kdown, t), 1);
    CHECK_EQ(display_saver_input(&s, &kup, t + 100), 1);
    CHECK(display_saver_dark(&s, 30, 0, t + 100 + 30 * 60000u));
    t += 100 + 30 * 60000u;
    CHECK_EQ(display_saver_input(&s, &kdown, t), 1);
    CHECK_EQ(display_saver_input(&s, &kdown, t + DISPLAY_EAT_MS + 1), 0);
    /* switched OFF while dark: lit */
    CHECK(display_saver_dark(&s, 15, 0, t + 60 * 60000u));
    CHECK(!display_saver_dark(&s, 0, 0, t + 60 * 60000u + 1));
}

int main(void)
{
    levels();
    codes();
    saver();
    return check_done("test_display");
}
