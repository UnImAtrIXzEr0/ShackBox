/* WSPR as an Open705 digital mode (transmit only): the Rust functions in a
 * struct dv_mode. Add it to Open705 the way aprs_mode.c describes. */
#include "modes.h"
#include "open705_wspr.h"

const struct dv_mode dv_wspr = {
    .name       = "WSPR",
    .rx_start   = o705_wspr_rx_start,
    .rx_samples = o705_wspr_rx_samples,
    .tx_start   = o705_wspr_tx_start,
    .tx_sample  = o705_wspr_tx_sample,
    .tx_stop    = o705_wspr_tx_stop,
};
