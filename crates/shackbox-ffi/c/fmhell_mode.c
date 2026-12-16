/* FM Hell as a ShackBox firmware digital mode, both ways: the Rust functions in a
 * struct dv_mode. Receive takes the FM discriminator, transmit gives the
 * frequency. The shift defaults to 245 Hz (IZ8BLY's FSK-Hell; not the MSK FM-Hell): set it
 * with sbx_fmhell_rx_init / sbx_fmhell_tx_config. */
#include "modes.h"
#include "shackbox_fmhell.h"

const struct dv_mode dv_fmhell = {
    .name       = "FM Hell",
    .rx_start   = sbx_fmhell_rx_start,
    .rx_samples = sbx_fmhell_rx_samples,
    .tx_start   = sbx_fmhell_tx_start,
    .tx_sample  = sbx_fmhell_tx_sample,
    .tx_stop    = sbx_fmhell_tx_stop,
};
