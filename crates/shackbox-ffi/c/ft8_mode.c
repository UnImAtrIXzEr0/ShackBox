/* FT8 as a Shackbox firmware digital mode, transmit only: the Rust functions in a
 * struct dv_mode. Add it to the firmware the way aprs_mode.c describes.
 *
 * FT8 receive does not come through this struct: it needs SSB audio at
 * 12 kHz (sbx_ft8_push), not the FM discriminator that rx_samples gets, so
 * the two receive entries here do nothing on purpose. */
#include "modes.h"
#include "shackbox_ft8.h"

static void ft8_rx_start(void) {}
static void ft8_rx_samples(const int16_t *x, int n) { (void)x; (void)n; }

const struct dv_mode dv_ft8 = {
    .name       = "FT8",
    .rx_start   = ft8_rx_start,
    .rx_samples = ft8_rx_samples,
    .tx_start   = sbx_ft8_tx_start,
    .tx_sample  = sbx_ft8_tx_sample,
    .tx_stop    = sbx_ft8_tx_stop,
};
