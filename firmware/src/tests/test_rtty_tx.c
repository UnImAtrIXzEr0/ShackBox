/* rtty_tx: RTTY transmit (app/rtty_tx.c) on the PC: the refusals
 * (Transmit OFF first, before anything is queued or asked), the one way
 * it asks (radio_tx_ask, TXG_SRC_RTTY), the tones it makes (mark and
 * space where the page says, below the dial in LSB), how long a line
 * takes, and how the transmission ends: the text out, RTTY_TX_ASK_S at
 * the latest, Transmit turned OFF, a refusal. With the host build of
 * shackbox-modes (SBX_MODES_HOST_LIB) its own transmitter; without, a
 * stand-in (RTTY_FAKE_LIB) for all but the tones' check. */
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "FreeRTOS.h"
#include "radio.h"
#include "tx_guard.h"
#include "modes.h"
#include "shackbox_rtty.h"

struct radio_state radio;
struct radio_tx_state radio_tx;
volatile int radio_want_tx, radio_tx_hold, radio_tx_end, radio_tx_digital;
static int asks, asked_s, asked_src = -1;

void radio_tx_ask(int seconds, int src)
{
    asks++;
    asked_s = seconds;
    asked_src = src;
}

#ifdef RTTY_FAKE_LIB
/* the stand-in: a character's 7.5 bits on mark, at 45.45 bd */
static struct {
    int queued, sent, on, cfg_ok;
    long left;
    int mark;
} fl;

int sbx_rtty_tx_config(int baud_code, int mark_hz, int shift_hz, int reverse)
{
    fl.cfg_ok = baud_code >= 0 && baud_code <= 3 && mark_hz > 0 && shift_hz > 0;
    fl.mark = mark_hz;
    return fl.cfg_ok ? 0 : -1;
}

int sbx_rtty_tx_send(const char *text)
{
    int n = 0;

    while (text[n])
        n++;
    fl.queued += n;
    return n;
}

int sbx_rtty_tx_queued(void) { return fl.queued; }
void sbx_rtty_tx_keep_open(int on) { (void)on; }

void sbx_rtty_tx_start(void)
{
    fl.on = 1;
    fl.left = (long)fl.queued * 7 * 24000 / 45 + (long)fl.queued * 24000 / 90;
}

int sbx_rtty_tx_sample(int16_t mic, int16_t *out3)
{
    (void)mic;
    for (int k = 0; k < 3; k++)
        out3[k] = (int16_t)(fl.mark * 32768 / 4000);
    if (fl.left <= 0) {
        fl.queued = 0;
        return 0;
    }
    fl.left -= 3;
    return 1;
}

void sbx_rtty_tx_stop(void) { fl.left = 0, fl.queued = 0; }
#endif

#include "../app/rtty_tx.c"

#define HZ_14 14080000u

static void reset(void)
{
    memset(&radio_tx, 0, sizeof radio_tx);
    radio_want_tx = radio_tx_hold = radio_tx_end = radio_tx_digital = 0;
    asks = 0;
    asked_src = -1;
    memset(&t, 0, sizeof t);
}

/* Refused, and why, nothing asked for or queued */
static void refusals(void)
{
    reset();
    tx_guard_set_enabled(0);
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, HZ_14, RADIO_USB), TXG_TX_OFF);
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, HZ_14, RADIO_CW), TXG_TX_OFF);     /* OFF first */
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, 50300000u, RADIO_USB), TXG_TX_OFF);
    tx_guard_set_enabled(1);
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, HZ_14, RADIO_CW), TXG_NO_MODE);
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, HZ_14, RADIO_FM), TXG_NO_MODE);
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, 50300000u, RADIO_USB), TXG_OUT_OF_BAND);
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, RTTY_TX_HF_TOP, RADIO_LSB), TXG_OUT_OF_BAND);
    CHECK_EQ(rtty_tx_send("", 0, 2125, 170, 0, HZ_14, RADIO_USB), TXG_LOCKED);
    CHECK_EQ(rtty_tx_send(0, 0, 2125, 170, 0, HZ_14, RADIO_USB), TXG_LOCKED);
    {
        char longer[RTTY_TX_TEXT + 1];

        memset(longer, 'E', RTTY_TX_TEXT);
        longer[RTTY_TX_TEXT] = 0;
        CHECK_EQ(rtty_tx_send(longer, 0, 2125, 170, 0, HZ_14, RADIO_USB), TXG_LOCKED);
        longer[RTTY_TX_TEXT - 1] = 0;
        CHECK_EQ(rtty_tx_send(longer + 1, 9, 2125, 170, 0, HZ_14, RADIO_USB), TXG_LOCKED);  /* no such baud */
    }
    radio_tx_digital = 1;               /* FT8 keyed */
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, HZ_14, RADIO_USB), TXG_LOCKED);
    radio_tx_digital = 0;
    radio_tx.on = 1;                    /* the PTT, say */
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, HZ_14, RADIO_USB), TXG_LOCKED);
    radio_tx.on = 0;
    CHECK_EQ(asks, 0);
    CHECK_EQ(radio_tx_digital, 0);
    CHECK(rtty_tx_mode() == 0);
    CHECK_EQ(rtty_tx_on_air(), 0);
    /* asked: once, RTTY's own, the digital modulator; not twice */
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, HZ_14, RADIO_USB), TXG_OK);
    CHECK_EQ(asks, 1);
    CHECK_EQ(asked_src, TXG_SRC_RTTY);
    CHECK_EQ(asked_s, RTTY_TX_ASK_S);
    CHECK_EQ(radio_tx_digital, 1);
    CHECK(rtty_tx_mode() != 0 && strcmp(rtty_tx_mode()->name, "RTTY") == 0);
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, HZ_14, RADIO_USB), TXG_LOCKED);
    CHECK_EQ(asks, 1);
    sbx_rtty_tx_stop();
}

/* RTTY's rules in tx_guard: automatic, a key-down limit within the
 * request's 30 s, tries and an hourly budget */
static void rules(void)
{
    static const uint8_t table[8] = { 0x10, 0x20, 0x40, 0x60, 0x90, 0xB0, 0xE0, 0xF0 };
    const struct tx_guard_rule *r = &tx_guard_rules[TXG_SRC_RTTY];

    CHECK(TXG_SRC_AUTOMATIC(TXG_SRC_RTTY));
    CHECK(r->key_s > RTTY_TX_ASK_S && r->key_s <= RTTY_TX_ASK_S + 1);
    CHECK(r->tries > 0 && r->per_hour > 0);
    tx_guard_init();
    CHECK_EQ(tx_guard_ceiling(), 1);    /* 1 %: as every mode, the drive */
    CHECK(tx_guard_drive_target(table, 100, -1) <= tx_guard_drive_of(table, 1));
}

/* The voc task's part, as voc_cmd.c runs it: tx_start, then samples
 * until the transmitter says it is done. The frequencies (Hz) kept in a
 * histogram; the samples sent returned. */
static long hist[8001];

static long run_out(int lsb)
{
    const struct dv_mode *m = rtty_tx_mode();
    int16_t out[LINK_TX_PER];
    long n = 0;

    memset(hist, 0, sizeof hist);
    CHECK(m != 0);
    if (!m)
        return 0;
    m->tx_start();
    while (n < 24000L * 40) {
        int r = m->tx_sample(0, out);

        for (int k = 0; k < LINK_TX_PER; k++) {
            int hz = (int)((long)out[k] * 4000 / 32768);

            if (lsb)
                CHECK(out[k] <= 0);
            if (hz >= -4000 && hz <= 4000)
                hist[hz + 4000]++;
        }
        n += LINK_TX_PER;
        if (!r)
            break;
    }
    return n;
}

/* the share of samples within 3 Hz of @hz */
static double near(int hz)
{
    long in = 0, all = 0;

    for (int k = 0; k <= 8000; k++) {
        all += hist[k];
        if (abs(k - 4000 - hz) <= 3)
            in += hist[k];
    }
    return all ? (double)in / (double)all : 0.0;
}

static void tones(int mode, int reverse)
{
    int lsb = mode == RADIO_LSB, sign = lsb ? -1 : 1;
    const char *text = "RYRYRY CQ CQ DE TEST";
    long n;
    double s_ms, want_ms = (double)(strlen(text) + 2) * 7.5 * 22.0;   /* the line and CR LF */

    /* a line refused before the voc task ran it: not sent with the next */
    reset();
    CHECK_EQ(rtty_tx_send("RYRYRYRYRYRYRYRYRYRYRYRYRYRYRYRY", 0, 2125, 170, reverse, HZ_14, mode), TXG_OK);
    rtty_tx_stop();
    reset();
    CHECK_EQ(rtty_tx_send(text, 0, 2125, 170, reverse, HZ_14, mode), TXG_OK);
    n = run_out(lsb);
    s_ms = (double)n / 24.0;
    printf("%s%s, 45.45 bd: %.0f ms for %d characters (%.0f ms at 7.5 bits each)", lsb ? "LSB" : "USB",
           reverse ? " reversed" : "", s_ms, (int)strlen(text) + 2, want_ms);
    CHECK(s_ms >= want_ms * 0.9);
    CHECK(s_ms <= want_ms * 1.1);       /* this line alone */
    CHECK(s_ms < RTTY_TX_ASK_S * 1000.0);
#ifndef RTTY_FAKE_LIB
    {
        double m = near(sign * 2125), s = near(sign * (reverse ? 2125 - 170 : 2295));

        printf("; mark %.0f %%, space %.0f %% of the samples within 3 Hz\n", 100 * m, 100 * s);
        CHECK(m > 0.2 && s > 0.2);
        CHECK(m + s > 0.95);            /* nothing much anywhere else */
    }
#else
    printf("\n");
    CHECK(near(sign * 2125) > 0.95);
#endif
    sbx_rtty_tx_stop();
}

/* how it ends, as radio.c and the voc task go */
static void ending(void)
{
    /* the text out: the voc task lets go of the hold, the gui ends it */
    reset();
    host_rtos_ticks = 1000;
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, HZ_14, RADIO_USB), TXG_OK);
    radio_want_tx = 30;                 /* radio_tx_ask's, in effect */
    radio_tx.on = 1;
    host_rtos_ticks += 100;
    rtty_tx_poll();
    radio_tx_hold = 1;
    host_rtos_ticks += 1000;
    rtty_tx_poll();
    CHECK_EQ(radio_want_tx, 30);        /* sending: kept */
    radio_tx_hold = 0;
    rtty_tx_poll();
    CHECK_EQ(radio_want_tx, 0);         /* out: ended */
    radio_tx.on = 0;
    rtty_tx_poll();
    CHECK_EQ(rtty_tx_on_air(), 0);
    CHECK_EQ(radio_tx_digital, 0);
    CHECK(rtty_tx_mode() == 0);
    sbx_rtty_tx_stop();
    /* never let go by the voc task: ended at RTTY_TX_ASK_S + 1 */
    reset();
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, HZ_14, RADIO_USB), TXG_OK);
    radio_want_tx = 30;
    radio_tx.on = 1;
    radio_tx_hold = 1;
    host_rtos_ticks += RTTY_TX_ASK_S * 1000;
    rtty_tx_poll();
    CHECK_EQ(radio_want_tx, 30);
    host_rtos_ticks += 1001;
    rtty_tx_poll();
    CHECK_EQ(radio_want_tx, 0);
    radio_tx.on = 0;
    rtty_tx_poll();
    CHECK_EQ(radio_tx_digital, 0);
    sbx_rtty_tx_stop();
    /* Transmit turned OFF while sending: ended at once */
    reset();
    tx_guard_set_enabled(1);
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, HZ_14, RADIO_USB), TXG_OK);
    radio_want_tx = 30;
    radio_tx.on = 1;
    radio_tx_hold = 1;
    host_rtos_ticks += 100;
    rtty_tx_poll();
    CHECK_EQ(radio_want_tx, 30);
    tx_guard_set_enabled(0);
    rtty_tx_poll();
    CHECK_EQ(radio_want_tx, 0);
    radio_tx.on = 0;
    host_rtos_ticks += 600;
    rtty_tx_poll();
    CHECK_EQ(rtty_tx_on_air(), 0);
    tx_guard_set_enabled(1);
    sbx_rtty_tx_stop();
    /* refused by radio.c (tx_guard): never on, given up after 500 ms */
    reset();
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, HZ_14, RADIO_USB), TXG_OK);
    host_rtos_ticks += 400;
    rtty_tx_poll();
    CHECK_EQ(rtty_tx_on_air(), 1);
    host_rtos_ticks += 200;
    rtty_tx_poll();
    CHECK_EQ(rtty_tx_on_air(), 0);
    CHECK_EQ(radio_tx_digital, 0);
    CHECK_EQ(rtty_tx_send("CQ", 0, 2125, 170, 0, HZ_14, RADIO_USB), TXG_OK);    /* free again */
    /* the page closed while sending: ended now, the modulator given back */
    radio_want_tx = 30;
    radio_tx.on = 1;
    rtty_tx_stop();
    CHECK_EQ(radio_want_tx, 0);
    CHECK_EQ(rtty_tx_on_air(), 0);
    CHECK_EQ(radio_tx_digital, 0);
    CHECK(rtty_tx_mode() == 0);
    radio_want_tx = 30;
    rtty_tx_stop();                     /* not ours: left alone */
    CHECK_EQ(radio_want_tx, 30);
    sbx_rtty_tx_stop();
}

int main(void)
{
#ifdef RTTY_FAKE_LIB
    printf("transmitter: the test's stand-in (no host build of shackbox-modes)\n");
#else
    printf("transmitter: shackbox-modes' own (its host build)\n");
#endif
    tx_guard_init();
    refusals();
    rules();
    tx_guard_set_enabled(1);
    tones(RADIO_USB, 0);
    tones(RADIO_LSB, 0);
    tones(RADIO_USB, 1);
    ending();
    return check_done("test_rtty_tx");
}
