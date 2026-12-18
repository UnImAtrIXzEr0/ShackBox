/* RTTY transmit: see rtty_tx.h */
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "modes.h"
#include "radio.h"
#include "rtty_tx.h"
#include "shackbox_rtty.h"
#include "tx_guard.h"

#define REFUSED_MS 500                  /* not on by then: refused */

static struct {
    volatile uint8_t keyed;             /* asked for, until the transmitter is off again */
    volatile uint8_t lsb;               /* the frequencies negated (the voc task reads it) */
    uint8_t went_on, held;
    TickType_t at;
} t;

/* dv_rtty: the library's transmitter; nothing to receive this way */
static void rx_start(void) {}
static void rx_samples(const int16_t *x, int n) { (void)x; (void)n; }

static int tx_sample(int16_t mic, int16_t *out)
{
    int r = sbx_rtty_tx_sample(mic, out);

    if (t.lsb)                          /* LSB: below the dial */
        for (int k = 0; k < LINK_TX_PER; k++)
            out[k] = out[k] == INT16_MIN ? INT16_MAX : (int16_t)-out[k];
    return r;
}

static const struct dv_mode dv_rtty = {
    .name       = "RTTY",
    .rx_start   = rx_start,
    .rx_samples = rx_samples,
    .tx_start   = sbx_rtty_tx_start,
    .tx_sample  = tx_sample,
    .tx_stop    = sbx_rtty_tx_stop,
};

int rtty_tx_send(const char *text, int baud, int mark, int shift, int reverse, uint32_t hz, int mode)
{
    int n;

    if (!tx_guard_enabled())
        return TXG_TX_OFF;              /* the master switch first */
    if (mode != RADIO_USB && mode != RADIO_LSB)
        return TXG_NO_MODE;
    if (hz >= RTTY_TX_HF_TOP)
        return TXG_OUT_OF_BAND;
    n = text ? (int)strlen(text) : 0;
    if (n == 0 || n >= RTTY_TX_TEXT || t.keyed || radio_tx_digital || radio_tx.on ||
        sbx_rtty_tx_config(baud, mark, shift, reverse))
        return TXG_LOCKED;
    /* the voc task runs the transmitter only once keyed: ours to load,
       anything left from a line refused before it ran dropped first */
    sbx_rtty_tx_stop();                 /* (never kept open: it ends when dry) */
    sbx_rtty_tx_send(text);
    sbx_rtty_tx_send("\r\n");          /* the receiver's line ended */
    t.lsb = mode == RADIO_LSB;
    t.went_on = t.held = 0;
    t.at = xTaskGetTickCount();
    t.keyed = 1;
    radio_tx_digital = 1;
    radio_tx_ask(RTTY_TX_ASK_S, TXG_SRC_RTTY);  /* tx_guard.h: RTTY's limits */
    return TXG_OK;
}

void rtty_tx_poll(void)
{
    TickType_t on;

    if (!t.keyed)
        return;
    on = xTaskGetTickCount() - t.at;
    if (radio_tx.on)
        t.went_on = 1;
    if (radio_tx_hold)
        t.held = 1;
    /* the text out (the voc task let go), too long, or Transmit OFF */
    if ((t.held && !radio_tx_hold) || on > pdMS_TO_TICKS((RTTY_TX_ASK_S + 1) * 1000) || !tx_guard_enabled())
        radio_want_tx = 0;
    if (on > pdMS_TO_TICKS(REFUSED_MS) && !radio_tx.on) {
        t.keyed = 0;                    /* off (or refused: tx_guard's note says why) */
        radio_tx_digital = 0;
    }
}

void rtty_tx_stop(void)
{
    if (!t.keyed)
        return;
    radio_want_tx = 0;                  /* a bare write: to stop only */
    t.keyed = 0;                        /* the voc task's mode gone: it lets go */
    radio_tx_digital = 0;
}

int rtty_tx_on_air(void)
{
    return t.keyed;
}

const struct dv_mode *rtty_tx_mode(void)
{
    return t.keyed && radio_tx_digital ? &dv_rtty : 0;
}
