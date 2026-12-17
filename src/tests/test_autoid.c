/* autoid.c: the mode detector's answers as labels on the band scope, their
 * place in RF, their age, what a touch on one opens, and when the
 * detector may run beside FT8, FT4 and WSPR */
#include "host.h"
#include "../app/ft8_slot.c"
#include "../app/ft8_view.c"
#include "../ui/lanes.c"
#include "../app/dig_tune.c"
#include "../app/hell_strip.c"
#include "../drivers/passband.c"
#include "../app/autoid.c"

static const struct autoid_side USB = { 0, 0, 0 }, LSB = { 0, 1, 0 }, CW = { 0, 0, 600 },
                                RTTY = { 0, 1, 2125 }, FM = { 1, 0, 0 };

/* ---- the detector's codes as labels */

static void test_labels(void)
{
    static const struct { int code, label; const char *text; } t[] = {
        { O705_DET_CW, AID_CW, "CW" },
        { O705_DET_RTTY, AID_RTTY, "RTTY 170" },
        { O705_DET_AFSK1200, AID_AFSK, "AFSK" },
        { O705_DET_HELL, AID_HELL, "Hell" },
        { O705_DET_FT8, AID_FT8, "FT8" },
        { O705_DET_PSK31, AID_PSK31, "PSK31" },
        { O705_DET_PSK63, AID_PSK63, "PSK63" },
        { O705_DET_WSPR, AID_WSPR, "WSPR" },
        { O705_DET_SSTV, AID_SSTV, "SSTV" },
    };
    char s[16];

    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
        int l = autoid_label(t[i].code, 1, 14100000);

        CHECK_EQ(l, t[i].label);
        autoid_text(l, 170, s, sizeof s);
        CHECK_STR(s, t[i].text);
    }
    /* never a label for noise, a carrier, unknown, no answer, a code added later */
    CHECK_EQ(autoid_label(O705_DET_NOISE, 1, 14100000), AID_NONE);
    CHECK_EQ(autoid_label(O705_DET_CARRIER, 1, 14100000), AID_NONE);
    CHECK_EQ(autoid_label(O705_DET_UNKNOWN, 1, 14100000), AID_NONE);
    CHECK_EQ(autoid_label(-1, 1, 14100000), AID_NONE);
    CHECK_EQ(autoid_label(12, 1, 14100000), AID_NONE);
    autoid_text(AID_NONE, 0, s, sizeof s);
    CHECK_STR(s, "");
    autoid_text(99, 0, s, sizeof s);
    CHECK_STR(s, "");
    /* RTTY says its shift */
    autoid_text(AID_RTTY, 850, s, sizeof s);
    CHECK_STR(s, "RTTY 850");
    autoid_text(AID_RTTY, 0, s, sizeof s);
    CHECK_STR(s, "RTTY");
    autoid_text(AID_RTTY, 170, s, 6);   /* cut short, still ended */
    CHECK_STR(s, "RTTY ");
    /* FT8's answer on an FT4 dial in USB: "FT4?" (FT8's dial, LSB: FT8) */
    CHECK_EQ(autoid_label(O705_DET_FT8, 1, 14080000), AID_FT4Q);
    CHECK_EQ(autoid_label(O705_DET_FT8, 0, 14080000), AID_FT8);
    CHECK_EQ(autoid_label(O705_DET_FT8, 1, 14074000), AID_FT8);
    autoid_text(AID_FT4Q, 0, s, sizeof s);
    CHECK_STR(s, "FT4?");
}

/* ---- audio and RF */

static void test_rf(void)
{
    static const struct autoid_side *const sides[] = { &USB, &LSB, &CW, &RTTY };

    CHECK_EQ(autoid_rf(&USB, 14070000, 1500), 14071500);
    CHECK_EQ(autoid_rf(&LSB, 7040000, 1000), 7039000);
    CHECK_EQ(autoid_rf(&CW, 7030000, 600), 7030000);     /* at the pitch: on the dial */
    CHECK_EQ(autoid_rf(&CW, 7030000, 700), 7030100);
    CHECK_EQ(autoid_rf(&RTTY, 14080000, 2125), 14080000);    /* the mark: on the dial */
    CHECK_EQ(autoid_rf(&RTTY, 14080000, 2295), 14079830);    /* the space 170 Hz under */
    CHECK_EQ(autoid_rf(&FM, 144390000, 1700), 144390000);    /* FM: the station on the dial */

    /* the same sides as the scope's passband (drivers/passband.c): an
     * audio passband's edges go to the same RF edges both ways */
    for (unsigned k = 0; k < sizeof sides / sizeof sides[0]; k++) {
        const struct autoid_side *s = sides[k];

        for (int lo = 100; lo < 3000; lo += 350) {
            int hi = lo + 400, rl, rh, a = (int)(autoid_rf(s, 10000000, lo) - 10000000),
                b = (int)(autoid_rf(s, 10000000, hi) - 10000000);

            passband_rf(lo, hi, s->lower, s->bfo, &rl, &rh);
            CHECK_EQ(a < b ? a : b, rl);
            CHECK_EQ(a < b ? b : a, rh);
        }
        /* the dial that puts a signal at a tone: the signal then heard there */
        for (int t = 200; t <= 3000; t += 400) {
            uint32_t rf = 14123456, d = autoid_dial_for(s, 14120000, rf, t);

            CHECK_EQ(autoid_rf(s, d, t), rf);
        }
    }
    CHECK_EQ(autoid_dial_for(&FM, 144390000, 144400000, 1200), 144390000);     /* FM: never moved */
}

static void test_passband(void)
{
    int lo, hi;

    /* USB 300..2700 Hz: from 300 to 2700 Hz over the dial */
    passband_rf(300, 2700, 0, 0, &lo, &hi);
    CHECK(autoid_in_passband(&USB, 1000, 1050, lo, hi));
    CHECK(autoid_in_passband(&USB, 300, 2700, lo, hi));
    CHECK(!autoid_in_passband(&USB, 2690, 2750, lo, hi));
    CHECK(!autoid_in_passband(&USB, 200, 260, lo, hi));
    /* LSB: the same audio, RF under the dial */
    passband_rf(300, 2700, 1, 0, &lo, &hi);
    CHECK_EQ(lo, -2700);
    CHECK(autoid_in_passband(&LSB, 1000, 1170, lo, hi));
    CHECK(!autoid_in_passband(&USB, 1000, 1170, lo, hi));   /* the other side: not */
    /* CW 500 Hz about the pitch: 350..850 Hz of audio */
    passband_rf(350, 850, 0, 600, &lo, &hi);
    CHECK(autoid_in_passband(&CW, 600, 600, lo, hi));
    CHECK(!autoid_in_passband(&CW, 1000, 1000, lo, hi));
    /* no passband known: nothing labelled; FM, AM: what was heard passed */
    CHECK(!autoid_in_passband(&USB, 1000, 1000, 0, 0));
    CHECK(autoid_in_passband(&FM, 1200, 2200, 0, 0));
}

/* ---- the labels' places and ages */

static void test_marks(void)
{
    struct autoid_marks k;
    int a, b;

    autoid_clear(&k);
    CHECK_EQ(autoid_expire(&k, 0), 0);
    CHECK_EQ(autoid_put(&k, AID_NONE, &USB, 14070000, 1000, 0, 0), -1);    /* nothing */
    CHECK_EQ(autoid_expire(&k, 0), 0);
    /* RTTY in USB: the label at the middle of its two tones */
    a = autoid_put(&k, AID_RTTY, &USB, 14080000, 1000, 170, 1000);
    CHECK(a >= 0);
    CHECK_EQ(k.m[a].rf_hz, 14081085);
    CHECK_EQ(k.m[a].shift_hz, 170);
    /* CW: its shift ignored */
    b = autoid_put(&k, AID_CW, &USB, 14080000, 2000, 170, 1000);
    CHECK(b >= 0 && b != a);
    CHECK_EQ(k.m[b].rf_hz, 14082000);
    CHECK_EQ(k.m[b].shift_hz, 0);
    CHECK_EQ(autoid_expire(&k, 1000), 2);

    /* fresh, dimmed, gone */
    CHECK_EQ(autoid_age(&k.m[a], 1000), AID_AGE_FRESH);
    CHECK_EQ(autoid_age(&k.m[a], 1000 + AUTOID_FADE_MS - 1), AID_AGE_FRESH);
    CHECK_EQ(autoid_age(&k.m[a], 1000 + AUTOID_FADE_MS), AID_AGE_FADING);
    CHECK_EQ(autoid_age(&k.m[a], 1000 + AUTOID_GONE_MS - 1), AID_AGE_FADING);
    CHECK_EQ(autoid_age(&k.m[a], 1000 + AUTOID_GONE_MS), AID_AGE_GONE);
    CHECK(AUTOID_FADE_MS < AUTOID_GONE_MS);
    CHECK(AUTOID_GONE_MS >= 18000 && AUTOID_GONE_MS <= 22000);    /* "about 20 s" */
    CHECK(AUTOID_GONE_MS > 2 * 6000);   /* named again in the next window or two: never blinks */

    /* named again (a little off, within AUTOID_SAME_HZ): the same label, renewed */
    CHECK_EQ(autoid_put(&k, AID_RTTY, &USB, 14080000, 1040, 170, 15000), a);
    CHECK_EQ(autoid_age(&k.m[a], 15000 + AUTOID_FADE_MS - 1), AID_AGE_FRESH);
    CHECK_EQ(k.m[a].rf_hz, 14081125);
    /* the same signal, named another mode: the label changes, not doubled */
    CHECK_EQ(autoid_put(&k, AID_CW, &USB, 14080000, 2050, 0, 16000), b);
    CHECK_EQ(k.m[b].label, AID_CW);
    CHECK_EQ(autoid_expire(&k, 16000), 2);
    /* each ages from its own last naming: RTTY (15 s) first, then CW (16 s) */
    CHECK_EQ(autoid_expire(&k, 15000 + AUTOID_GONE_MS - 1), 2);
    CHECK_EQ(autoid_expire(&k, 15000 + AUTOID_GONE_MS), 1);
    CHECK_EQ(k.m[b].label, AID_CW);
    CHECK_EQ(k.m[a].label, AID_NONE);
    CHECK_EQ(autoid_expire(&k, 16000 + AUTOID_GONE_MS), 0);

    /* a fifth signal takes the oldest's place */
    autoid_clear(&k);
    for (int i = 0; i < AUTOID_MARKS; i++)
        CHECK_EQ(autoid_put(&k, AID_CW, &USB, 7000000, 500 + 500 * i, 0, 100u * (uint32_t)(i + 1)), i);
    CHECK_EQ(autoid_put(&k, AID_HELL, &USB, 7000000, 2900, 0, 1000), 0);
    CHECK_EQ(k.m[0].label, AID_HELL);
    CHECK_EQ(autoid_expire(&k, 1000), AUTOID_MARKS);
    /* ... a gone one's place first */
    CHECK_EQ(autoid_put(&k, AID_CW, &USB, 7000000, 2600, 0, 200 + AUTOID_GONE_MS), 1);

    /* the clock wrapping */
    autoid_clear(&k);
    a = autoid_put(&k, AID_CW, &USB, 7000000, 700, 0, 0xFFFFF000u);
    CHECK_EQ(autoid_age(&k.m[a], 0xFFFFF000u + AUTOID_FADE_MS), AID_AGE_FADING);
    CHECK_EQ(autoid_age(&k.m[a], 0xFFFFF000u + AUTOID_GONE_MS), AID_AGE_GONE);
}

/* ---- a touch: the page, set to the signal */

static struct autoid_mark mark(int label, const struct autoid_side *s, uint32_t dial, int audio, int shift)
{
    struct autoid_marks k;

    autoid_clear(&k);
    return k.m[autoid_put(&k, label, s, dial, audio, shift, 0)];
}

static int receive_page(enum page p)
{
    return p == P_NONE || p == P_CW || p == P_RTTY || p == P_APRS || p == P_BBS || p == P_HELL || p == P_FT8 ||
           p == P_WSPR || p == P_SSTV || p == P_PSK;
}

static void test_open(void)
{
    struct autoid_open o;
    struct autoid_mark m;

    /* CW in reach of the page's pitch: the pitch there, the dial left */
    m = mark(AID_CW, &USB, 14040000, 750, 0);
    autoid_open(&m, RADIO_USB, 14040000, &USB, 600, 980, &o);
    CHECK_EQ(o.page, P_CW);
    CHECK_EQ(o.tone_hz, 750);
    CHECK_EQ(o.move_hz, 0);
    CHECK_STR(o.note, "");
    /* out of it (2 kHz in USB): the page's pitch kept, the dial moved so the
     * signal is heard at it */
    m = mark(AID_CW, &USB, 14040000, 2000, 0);
    autoid_open(&m, RADIO_USB, 14040000, &USB, 600, 980, &o);
    CHECK_EQ(o.tone_hz, 600);
    CHECK_EQ(o.move_hz, 1400);
    CHECK_EQ(autoid_rf(&USB, 14040000 + (uint32_t)o.move_hz, o.tone_hz), m.rf_hz);
    CHECK_STR(o.note, "CW: the dial moved to bring it in");
    /* ... in LSB the other way */
    m = mark(AID_CW, &LSB, 7030000, 2000, 0);
    autoid_open(&m, RADIO_LSB, 7030000, &LSB, 700, 980, &o);
    CHECK_EQ(o.tone_hz, 700);
    CHECK_EQ(o.move_hz, -1300);
    CHECK_EQ(autoid_rf(&LSB, (uint32_t)(7030000 + o.move_hz), o.tone_hz), m.rf_hz);
    /* ... in CW mode at the radio's pitch */
    m = mark(AID_CW, &CW, 7030000, 600, 0);
    autoid_open(&m, RADIO_CW, 7030000, &CW, 600, 980, &o);
    CHECK_EQ(o.tone_hz, 600);
    CHECK_EQ(o.move_hz, 0);
    /* FM: the dial is never moved */
    m = mark(AID_CW, &FM, 145500000, 2000, 0);
    autoid_open(&m, RADIO_FM, 145500000, &FM, 600, 980, &o);
    CHECK_EQ(o.move_hz, 0);
    CHECK_EQ(o.tone_hz, DIG_CW_MAX);

    /* RTTY: the mark the higher RF; in USB the upper tone, space under it */
    m = mark(AID_RTTY, &USB, 14080000, 1000, 170);
    autoid_open(&m, RADIO_USB, 14080000, &USB, 600, 980, &o);
    CHECK_EQ(o.page, P_RTTY);
    CHECK_EQ(o.tone_hz, 1170);
    CHECK_EQ(o.shift_hz, 170);
    CHECK_EQ(o.reverse, 1);
    CHECK_EQ(o.move_hz, 0);
    CHECK_EQ(dig_space_hz(o.tone_hz, o.shift_hz, o.reverse), 1000);
    /* in LSB the lower tone, space above (the page's default) */
    m = mark(AID_RTTY, &LSB, 14080000, 2125, 170);
    autoid_open(&m, RADIO_LSB, 14080000, &LSB, 600, 980, &o);
    CHECK_EQ(o.tone_hz, 2125);
    CHECK_EQ(o.reverse, 0);
    /* RTTY mode: the mark on the dial at 2125 */
    m = mark(AID_RTTY, &RTTY, 14080000, 2125, 170);
    autoid_open(&m, RADIO_RTTY, 14080000, &RTTY, 600, 980, &o);
    CHECK_EQ(o.tone_hz, 2125);
    CHECK_EQ(o.reverse, 0);
    CHECK_EQ(m.rf_hz, 14079915);
    /* a shift not the page's: the nearest of 170, 200, 425, 850 */
    m = mark(AID_RTTY, &LSB, 14080000, 1000, 180);
    autoid_open(&m, RADIO_LSB, 14080000, &LSB, 600, 980, &o);
    CHECK_EQ(o.shift_hz, 170);
    m = mark(AID_RTTY, &LSB, 14080000, 1000, 830);
    autoid_open(&m, RADIO_LSB, 14080000, &LSB, 600, 980, &o);
    CHECK_EQ(o.shift_hz, 850);
    m = mark(AID_RTTY, &LSB, 14080000, 1000, 410);
    autoid_open(&m, RADIO_LSB, 14080000, &LSB, 600, 980, &o);
    CHECK_EQ(o.shift_hz, 425);
    /* a tone out of the page's range: the default mark, the dial moved to it */
    m = mark(AID_RTTY, &USB, 14080000, 2900, 850);
    autoid_open(&m, RADIO_USB, 14080000, &USB, 600, 980, &o);
    CHECK_EQ(o.tone_hz, AUTOID_RTTY_MARK);
    CHECK(o.move_hz != 0);
    CHECK_EQ(autoid_rf(&USB, (uint32_t)(14080000 + o.move_hz), o.tone_hz), autoid_rf(&USB, 14080000, 2900 + 850));
    {
        int space = dig_space_hz(o.tone_hz, o.shift_hz, o.reverse);

        CHECK(space >= DIG_RTTY_LO && space <= DIG_RTTY_HI);
    }

    /* AFSK: APRS in FM on 2 m; anywhere else packet, the BBS's page */
    m = mark(AID_AFSK, &FM, 144390000, 1200, 1000);
    autoid_open(&m, RADIO_FM, 144390000, &FM, 600, 980, &o);
    CHECK_EQ(o.page, P_APRS);
    autoid_open(&m, RADIO_FM, 144800000, &FM, 600, 980, &o);
    CHECK_EQ(o.page, P_APRS);
    autoid_open(&m, RADIO_FM, 145010000, &FM, 600, 980, &o);
    CHECK_EQ(o.page, P_APRS);
    autoid_open(&m, RADIO_FM, 148000001, &FM, 600, 980, &o);
    CHECK_EQ(o.page, P_BBS);
    autoid_open(&m, RADIO_FM, 445000000, &FM, 600, 980, &o);
    CHECK_EQ(o.page, P_BBS);
    autoid_open(&m, RADIO_USB, 144390000, &USB, 600, 980, &o);
    CHECK_EQ(o.page, P_BBS);
    CHECK_EQ(o.move_hz, 0);

    /* Hell: the tone on the signal, on a 10 Hz step */
    m = mark(AID_HELL, &USB, 14063000, 1234, 0);
    autoid_open(&m, RADIO_USB, 14063000, &USB, 600, 980, &o);
    CHECK_EQ(o.page, P_HELL);
    CHECK_EQ(o.tone_hz, hell_tone(1234));
    CHECK_EQ(o.move_hz, 0);
    m = mark(AID_HELL, &USB, 14063000, 3200, 0);
    autoid_open(&m, RADIO_USB, 14063000, &USB, 600, 1000, &o);
    CHECK_EQ(o.tone_hz, 1000);
    CHECK_EQ(o.move_hz, 2200);

    /* FT8 and FT4: the FT8 page in its mode; WSPR, SSTV their pages; none moves the dial */
    m = mark(AID_FT8, &USB, 14074000, 1500, 0);
    autoid_open(&m, RADIO_USB, 14074000, &USB, 600, 980, &o);
    CHECK_EQ(o.page, P_FT8);
    CHECK_EQ(o.ft4, 0);
    m = mark(AID_FT4Q, &USB, 14080000, 1500, 0);
    autoid_open(&m, RADIO_USB, 14080000, &USB, 600, 980, &o);
    CHECK_EQ(o.page, P_FT8);
    CHECK_EQ(o.ft4, 1);
    m = mark(AID_WSPR, &USB, 14095600, 1500, 0);
    autoid_open(&m, RADIO_USB, 14095600, &USB, 600, 980, &o);
    CHECK_EQ(o.page, P_WSPR);
    CHECK_EQ(o.move_hz, 0);
    m = mark(AID_SSTV, &USB, 14230000, 1500, 0);
    autoid_open(&m, RADIO_USB, 14230000, &USB, 600, 980, &o);
    CHECK_EQ(o.page, P_SSTV);
    CHECK_EQ(o.move_hz, 0);

    /* PSK31 / PSK63: the PSK page in the label's mode, its carrier on the
     * signal's audio tone (USB: above the dial; LSB: below it), nothing said */
    m = mark(AID_PSK31, &USB, 14070000, 1234, 0);
    autoid_open(&m, RADIO_USB, 14070000, &USB, 600, 980, &o);
    CHECK_EQ(o.page, P_PSK);
    CHECK_EQ(o.psk63, 0);
    CHECK_EQ(o.tone_hz, 1234);
    CHECK_EQ(o.move_hz, 0);
    CHECK_STR(o.note, "");
    m = mark(AID_PSK63, &LSB, 7040000, 1850, 0);
    autoid_open(&m, RADIO_LSB, 7040000, &LSB, 600, 980, &o);
    CHECK_EQ(o.page, P_PSK);
    CHECK_EQ(o.psk63, 1);
    CHECK_EQ(o.tone_hz, 1850);
    CHECK_EQ(o.move_hz, 0);
    CHECK_STR(o.note, "");
    /* at the page's range ends: kept; past them: the page's first carrier,
     * the dial moved so the signal lands on it */
    m = mark(AID_PSK31, &USB, 14070000, AUTOID_PSK_LO, 0);
    autoid_open(&m, RADIO_USB, 14070000, &USB, 600, 980, &o);
    CHECK_EQ(o.tone_hz, AUTOID_PSK_LO);
    CHECK_EQ(o.move_hz, 0);
    m = mark(AID_PSK31, &USB, 14070000, AUTOID_PSK_HI + 200, 0);
    autoid_open(&m, RADIO_USB, 14070000, &USB, 600, 980, &o);
    CHECK_EQ(o.tone_hz, AUTOID_PSK_HOME);
    CHECK_EQ(o.move_hz, AUTOID_PSK_HI + 200 - AUTOID_PSK_HOME);
    CHECK(o.note[0] != 0);              /* "the dial moved" */
    /* a CW label after a PSK63 one: the mode flag not left over */
    m = mark(AID_CW, &USB, 14070000, 800, 0);
    autoid_open(&m, RADIO_USB, 14070000, &USB, 600, 980, &o);
    CHECK_EQ(o.psk63, 0);

    /* every label, every side, any tone: a receive page (or none), and a
     * dial moved only for CW, RTTY and Hell, to bring the signal to the
     * page's tone */
    {
        static const struct autoid_side *const sides[] = { &USB, &LSB, &CW, &RTTY, &FM };
        static const int modes[] = { RADIO_USB, RADIO_LSB, RADIO_CW, RADIO_RTTY, RADIO_FM };

        for (int l = AID_NONE; l < AID_LABELS; l++)
            for (unsigned k = 0; k < 5; k++)
                for (int t = 300; t <= 3500; t += 160) {
                    struct autoid_mark x = { l, 0, t, l == AID_RTTY || l == AID_AFSK ? 170 : 0, 0 };

                    x.rf_hz = autoid_rf(sides[k], 14000000, t);
                    autoid_open(&x, modes[k], 14000000, sides[k], 600, 980, &o);
                    CHECK(receive_page(o.page));
                    if (o.move_hz)
                        CHECK(l == AID_CW || l == AID_RTTY || l == AID_HELL || l == AID_PSK31 ||
                              l == AID_PSK63);
                    if (o.move_hz && l != AID_RTTY)
                        CHECK_EQ(autoid_rf(sides[k], (uint32_t)(14000000 + o.move_hz), o.tone_hz), x.rf_hz);
                    if (l == AID_NONE)
                        CHECK_EQ(o.page, P_NONE);
                }
    }
}

/* ---- when it runs, and the work area handed over */

static struct autoid_in base(void)
{
    struct autoid_in in = { 0 };

    in.setting = 1;
    in.scope_shown = 1;
    in.radio_mode = RADIO_USB;
    in.owner = O705_RXMODE_NONE;
    return in;
}

static void test_run(void)
{
    struct autoid_in in = base();
    char t[40];

    CHECK_EQ(autoid_run(&in), AID_RUN);
    in.owner = O705_RXMODE_DETECT;      /* its own */
    CHECK_EQ(autoid_run(&in), AID_RUN);
    autoid_busy_text(&in, t, sizeof t);
    CHECK_STR(t, "");
    in = base();
    in.setting = 0;                     /* OFF, the default: nothing runs */
    CHECK_EQ(autoid_run(&in), AID_OFF);
    in.ft8_on = 1;
    CHECK_EQ(autoid_run(&in), AID_OFF);
    autoid_busy_text(&in, t, sizeof t);
    CHECK_STR(t, "");
    in = base();
    in.scope_shown = 0;                 /* a page over the scope */
    CHECK_EQ(autoid_run(&in), AID_HIDDEN);
    /* the modes: SSB, CW, RTTY, AM, FM; not WFM nor digital voice */
    for (int m = 0; m < RADIO_MODES; m++) {
        in = base();
        in.radio_mode = m;
        CHECK_EQ(autoid_run(&in), m <= RADIO_FM ? AID_RUN : AID_MODE);
        CHECK_EQ(autoid_mode_ok(m), m <= RADIO_FM);
    }
    /* FT8 / FT4 (its page or background) or WSPR asking, or holding: paused,
     * and the scope says who */
    in = base();
    in.ft8_on = 1;
    CHECK_EQ(autoid_run(&in), AID_BUSY);
    autoid_busy_text(&in, t, sizeof t);
    CHECK_STR(t, "Labels paused: FT8");
    in.owner = O705_RXMODE_DETECT;      /* still holding it: it must let go */
    CHECK_EQ(autoid_run(&in), AID_BUSY);
    in = base();
    in.wspr_on = 1;
    CHECK_EQ(autoid_run(&in), AID_BUSY);
    autoid_busy_text(&in, t, sizeof t);
    CHECK_STR(t, "Labels paused: WSPR");
    in = base();
    in.owner = O705_RXMODE_FT4;
    CHECK_EQ(autoid_run(&in), AID_BUSY);
    autoid_busy_text(&in, t, sizeof t);
    CHECK_STR(t, "Labels paused: FT4");
    in.owner = O705_RXMODE_WSPR;
    autoid_busy_text(&in, t, sizeof t);
    CHECK_STR(t, "Labels paused: WSPR");
    in.owner = 7;                       /* a user added later */
    CHECK_EQ(autoid_run(&in), AID_BUSY);
    autoid_busy_text(&in, t, sizeof t);
    CHECK_STR(t, "Labels paused");
    autoid_busy_text(&in, t, 8);
    CHECK_STR(t, "Labels ");
}

/* The hand-over, as the tasks run it: the detector's (autoid_rx.c: claims
 * at RUN, lets go at anything else), FT8's (ft8_rx.c: claims while on,
 * tries again each round when refused). FT8 in background turning on must
 * get the area within a round or two, and the two never hold it at once. */
static int area;

static int claim(int mode)
{
    if (area != O705_RXMODE_NONE && area != mode)
        return O705_RXMODE_BUSY;
    area = mode;
    return 0;
}

static void release(int mode)
{
    if (area == mode)
        area = O705_RXMODE_NONE;
}

static void test_hand_over(void)
{
    struct autoid_in in = base();
    int det_held = 0, ft8_held = 0, ft8_on = 0, waited = 0;

    area = O705_RXMODE_NONE;
    for (int round = 0; round < 40; round++) {
        if (round == 10)
            ft8_on = 1;                 /* FT8 in background starts (a band change to an FT8 dial) */
        if (round == 30)
            ft8_on = 0;
        /* the detector's round: what the gui computed */
        in.ft8_on = ft8_on;
        in.owner = area;
        if (autoid_run(&in) == AID_RUN) {
            if (!det_held && !claim(O705_RXMODE_DETECT))
                det_held = 1;
        } else if (det_held) {
            release(O705_RXMODE_DETECT);
            det_held = 0;
        }
        /* FT8's round */
        if (ft8_on && !ft8_held) {
            if (!claim(O705_RXMODE_FT8))
                ft8_held = 1;
            else
                waited++;
        } else if (!ft8_on && ft8_held) {
            release(O705_RXMODE_FT8);
            ft8_held = 0;
        }
        CHECK(!(det_held && ft8_held));
        if (round < 10 || round > 31)
            CHECK(det_held);            /* back as soon as FT8 has gone */
        if (round >= 11 && round < 30)
            CHECK(ft8_held);
    }
    CHECK(waited <= 1);
}

int main(void)
{
    test_labels();
    test_rf();
    test_passband();
    test_marks();
    test_open();
    test_run();
    test_hand_over();
    return check_done("test_autoid");
}
