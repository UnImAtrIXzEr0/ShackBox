/* Host check of the FT8 C interface the way the ShackBox firmware would call it: run
 * dv_ft8.tx_sample for a whole transmission and turn the frequency
 * samples back into channel symbols, then decode the same symbols'
 * message through sbx_ft8q.
 *   make -C crates/shackbox-ffi/c test   (needs Open705's src/modes/modes.h) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "modes.h"
#include "shackbox_ft8.h"
#include "shackbox_ft8q.h"
#include "shackbox_log.h"

extern const struct dv_mode dv_ft8;

#define SYM_SAMPLES 3840   /* 0.16 s at 24 kHz */

int main(void)
{
    if (sbx_ft8_set_message("THIS TEXT IS WAY TOO LONG FOR FT8") == 0)
        return 1;                                  /* refused */
    if (sbx_ft8_set_message("CQ W1BAW FN42"))
        return 2;
    uint8_t want[79];
    if (sbx_ft8_encode("CQ W1BAW FN42", want))
        return 3;

    sbx_ft8_set_offset_hz(1000);                  /* lowest tone 1000 Hz up */
    dv_ft8.tx_start();
    int16_t out[LINK_TX_PER];
    long n = 0, sum = 0;
    int got = 0, bad = 0;
    while (dv_ft8.tx_sample(0, out)) {
        for (int i = 0; i < LINK_TX_PER; i++, n++) {
            /* take the middle of each symbol, where the shaping has settled */
            if (n % SYM_SAMPLES >= SYM_SAMPLES / 2 - 100 && n % SYM_SAMPLES < SYM_SAMPLES / 2 + 100)
                sum += out[i];
            if ((n + 1) % SYM_SAMPLES == 0) {
                double hz = (sum / 200.0) * LINK_DEV_FULL / 32768.0 - 1000.0;
                int sym = (int)(hz / 6.25 + 0.5);
                if (got < 79 && sym != want[got]) bad++;
                got++;
                sum = 0;
            }
        }
    }
    dv_ft8.tx_stop();
    printf("%ld frequency samples, %d symbols, %.2f s, %d wrong\n", n, got, n / (double)LINK_RATE, bad);
    if (got != 79 || n != 79L * SYM_SAMPLES || bad)
        return 4;
    if (sbx_ft8_tx_pending() || dv_ft8.tx_sample(0, out))
        return 5;
    if (sbx_ft8_seconds_to_slot(1797299297u) >= 15 ||
        (1797299297u + sbx_ft8_seconds_to_slot(1797299297u)) % 15 != 0)
        return 6;

    /* The contact sequencer and the logbook, as the screen code would use them. */
    if (sbx_ft8q_init("W1BAW", "FN42"))
        return 7;
    sbx_log_set_call("W1BAW");
    sbx_ft8q_call_cq();
    uint8_t tx[48];
    if (sbx_ft8q_next_tx(tx, sizeof tx) <= 0 || strcmp((char *)tx, "CQ W1BAW FN42"))
        return 8;
    if (!sbx_ft8q_hear("W1BAW K1ABC FN31", -6))
        return 9;
    if (!sbx_ft8q_hear("W1BAW K1ABC R-02", -6))
        return 10;
    if (!sbx_ft8q_done_waiting() || sbx_ft8q_log_done(20261215u, 120000u, 14074000u))
        return 11;
    if (sbx_log_count() != 1)
        return 12;
    puts("PASS");
    return 0;
}
