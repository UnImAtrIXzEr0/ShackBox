/* Host check of the C interface, the way the Shackbox firmware would call it: queue a
 * beacon, run the transmitter as dv_aprs.tx_sample, turn its frequency
 * back into discriminator units and feed dv_aprs.rx_samples.
 *   make -C crates/shackbox-ffi/c test   (needs Open705's src/modes/modes.h) */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "modes.h"
#include "shackbox_aprs.h"

extern const struct dv_mode dv_aprs;

static char last[400];
static int heard;

static void on_frame(const char *tnc2, int len)
{
    printf("heard: %.*s\n", len, tnc2);
    snprintf(last, sizeof last, "%s", tnc2);
    heard++;
}

int main(void)
{
    sbx_aprs_on_frame(on_frame);
    if (sbx_aprs_set_call("W1BAW-9") || sbx_aprs_set_path("WIDE1-1,WIDE2-1"))
        return 1;
    if (sbx_aprs_send_position(43631300, -70325000, '/', 'R', "Open705 APRS test"))
        return 2;
    if (!sbx_aprs_tx_pending())
        return 3;

    dv_aprs.rx_start();
    dv_aprs.tx_start();
    int16_t out[LINK_TX_PER], disc[LINK_TX_PER];
    long n = 0;
    while (dv_aprs.tx_sample(0, out)) {
        for (int i = 0; i < LINK_TX_PER; i++) {
            float hz = out[i] * LINK_DEV_FULL / 32767.0f;
            disc[i] = (int16_t)(hz * LINK_DISC_PER_HZ);
        }
        dv_aprs.rx_samples(disc, LINK_TX_PER);
        n += LINK_TX_PER;
    }
    dv_aprs.tx_stop();
    int16_t quiet[480] = {0};
    dv_aprs.rx_samples(quiet, 480);

    printf("%ld samples sent (%.0f ms), %u frames ok\n", n, n / 24.0, sbx_aprs_frames_ok());
    if (heard != 1 || strcmp(last, "W1BAW-9>APZ705,WIDE1-1,WIDE2-1:=4337.88N/07019.50WROpen705 APRS test"))
        return 4;

    sbx_aprs_station s;
    if (sbx_aprs_station_count() != 1 || sbx_aprs_station_get(0, &s))
        return 5;
    printf("station %s %.5f %.5f symbol %c%c packets %u\n", s.name, s.lat, s.lon,
           s.symbol_table, s.symbol_code, s.packets);
    if (strcmp(s.name, "W1BAW-9") || fabs(s.lat - 43.6313333) > 1e-5 || fabs(s.lon + 70.325) > 1e-5)
        return 6;

    int id = sbx_aprs_send_message("K1ABC-7", "Hello from the 705");
    printf("message queued as #%d\n", id);
    if (id != 1)
        return 7;
    printf("PASS\n");
    return 0;
}
