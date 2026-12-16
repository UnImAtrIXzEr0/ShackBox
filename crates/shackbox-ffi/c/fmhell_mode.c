/* FM Hell as an Open705 digital mode, both ways: the Rust functions in a
 * struct dv_mode. Receive takes the FM discriminator, transmit gives the
 * frequency. The shift defaults to 245 Hz (IZ8BLY's FSK-Hell; not the MSK FM-Hell): set it
 * with o705_fmhell_rx_init / o705_fmhell_tx_config. */
#include "modes.h"
#include "open705_fmhell.h"

const struct dv_mode dv_fmhell = {
    .name       = "FM Hell",
    .rx_start   = o705_fmhell_rx_start,
    .rx_samples = o705_fmhell_rx_samples,
    .tx_start   = o705_fmhell_tx_start,
    .tx_sample  = o705_fmhell_tx_sample,
    .tx_stop    = o705_fmhell_tx_stop,
};
