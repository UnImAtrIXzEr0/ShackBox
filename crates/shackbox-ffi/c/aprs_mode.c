/* APRS as an Open705 digital mode: the Rust functions in a struct dv_mode.
 *
 * To add it to Open705 (see docs/INTEGRATION.md):
 *   - copy this file to src/modes/, and open705_aprs.h to src/include/;
 *   - declare `extern const struct dv_mode dv_aprs;` in src/modes/modes.h;
 *   - give it a receive code (RX_APRS 0x27 in src/dsp/rx.h) that the SHARC
 *     runs with rx_link, as it does RX_DSTAR .. RX_NXDN96;
 *   - link libshackbox_modes.a (built for armv7a-none-eabihf). */
#include "modes.h"
#include "open705_aprs.h"

const struct dv_mode dv_aprs = {
    .name       = "APRS",
    .rx_start   = o705_aprs_rx_start,
    .rx_samples = o705_aprs_rx_samples,
    .tx_start   = o705_aprs_tx_start,
    .tx_sample  = o705_aprs_tx_sample,
    .tx_stop    = o705_aprs_tx_stop,
};
