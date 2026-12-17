/* FT8 as an Open705 digital mode, transmit only: shackbox-modes' Rust
 * transmitter in a struct dv_mode (from shackbox-modes'
 * crates/shackbox-ffi/c/ft8_mode.c, MIT), run by the voc task while
 * ft8_tx.c keys for FT8 (voc_cmd.c mode_of). Receive does not come this
 * way: it needs the SSB audio (ft8_rx.c), not the discriminator. */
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
