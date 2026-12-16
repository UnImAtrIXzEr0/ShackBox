/* Host check of the WSPR C interface the way the ShackBox firmware would call it: run
 * dv_wspr.tx_sample for a whole transmission and turn the frequency
 * samples back into channel symbols.
 *   make -C crates/shackbox-ffi/c test   (needs Open705's src/modes/modes.h) */
#include <stdio.h>
#include <stdlib.h>
#include "modes.h"
#include "shackbox_wspr.h"

extern const struct dv_mode dv_wspr;

int main(void)
{
    if (sbx_wspr_set_message("W1BAW", "FN43", 23))
        return 1;
    if (sbx_wspr_set_message("W1BAW", "FN43", 22) == 0)   /* bad power refused */
        return 2;
    if (sbx_wspr_symbol(0) < 0 || sbx_wspr_symbol(162) != -1)
        return 3;

    dv_wspr.tx_start();
    int16_t out[LINK_TX_PER];
    long n = 0;
    int sym_seen[162], got = 0;
    long sum = 0;
    while (dv_wspr.tx_sample(0, out)) {
        for (int i = 0; i < LINK_TX_PER; i++, n++) {
            sum += out[i];
            if ((n + 1) % 16384 == 0) {          /* end of a symbol: tone from its mean */
                /* the 4 tones are 12 units apart, centred: -18 -6 6 18 */
                long mean = sum / 16384;
                sym_seen[got++] = (int)((mean + 18) / 12);
                sum = 0;
            }
        }
    }
    dv_wspr.tx_stop();
    printf("%ld frequency samples, %d symbols, %.1f s\n", n, got, n / (double)LINK_RATE);
    if (got != 162 || n != 162L * 16384)
        return 4;
    for (int i = 0; i < 162; i++)
        if (sym_seen[i] != sbx_wspr_symbol(i))
            return 5;
    if (sbx_wspr_tx_pending() || dv_wspr.tx_sample(0, out))
        return 6;
    if (sbx_wspr_seconds_to_start(1797299297u) > 120 ||
        (1797299297u + sbx_wspr_seconds_to_start(1797299297u)) % 120 != 1)
        return 7;
    puts("PASS");
    return 0;
}
