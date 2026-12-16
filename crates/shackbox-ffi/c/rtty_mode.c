/* RTTY as a ShackBox firmware digital mode, transmit only: the Rust functions in a
 * struct dv_mode. Receive needs SSB audio (sbx_rtty_rx_push), not the FM
 * discriminator that rx_samples gets, so the two receive entries do
 * nothing on purpose. */
#include "modes.h"
#include "shackbox_rtty.h"

static void rtty_rx_start(void) {}
static void rtty_rx_samples(const int16_t *x, int n) { (void)x; (void)n; }

const struct dv_mode dv_rtty = {
    .name       = "RTTY",
    .rx_start   = rtty_rx_start,
    .rx_samples = rtty_rx_samples,
    .tx_start   = sbx_rtty_tx_start,
    .tx_sample  = sbx_rtty_tx_sample,
    .tx_stop    = sbx_rtty_tx_stop,
};
