/* WSPR as a Shackbox firmware digital mode (transmit only): the Rust functions in a
 * struct dv_mode. Add it to the firmware the way aprs_mode.c describes. */
#include "modes.h"
#include "shackbox_wspr.h"

const struct dv_mode dv_wspr = {
    .name       = "WSPR",
    .rx_start   = sbx_wspr_rx_start,
    .rx_samples = sbx_wspr_rx_samples,
    .tx_start   = sbx_wspr_tx_start,
    .tx_sample  = sbx_wspr_tx_sample,
    .tx_stop    = sbx_wspr_tx_stop,
};
