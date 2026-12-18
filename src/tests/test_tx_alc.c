/* tx_alc: the software ALC's step (drivers/tx_alc.c), which this build
 * does not run (TX_ALC_LOOP 0, tx_alc.h says what must be measured
 * first). Its rules: down while the ALC meter is high, back up slowly
 * while it is low, unchanged without a reading, never above 1 and never
 * under the floor; anything not a trim taken as 1. */
#include <stdio.h>
#include "host.h"
#include "../drivers/tx_alc.c"

int main(void)
{
    int q = TX_ALC_ONE, n, last;

    CHECK_EQ(TX_ALC_LOOP, 0);           /* OFF until the bench says (tx_alc.h) */
    CHECK_EQ(tx_alc_step(TX_ALC_ONE, -1), TX_ALC_ONE);         /* no reading */
    CHECK_EQ(tx_alc_step(TX_ALC_ONE, 0), TX_ALC_ONE);          /* low: at 1 already */
    CHECK_EQ(tx_alc_step(TX_ALC_ONE, TX_ALC_LOW), TX_ALC_ONE); /* between: as it is */
    CHECK_EQ(tx_alc_step(20000, TX_ALC_HIGH), 20000);
    CHECK_EQ(tx_alc_step(20000, -1), 20000);
    CHECK_EQ(tx_alc_step(TX_ALC_ONE + 1, -1), TX_ALC_ONE);     /* not a trim */
    CHECK_EQ(tx_alc_step(0, -1), TX_ALC_ONE);
    CHECK_EQ(tx_alc_step(-5, 100), TX_ALC_DOWN);
    /* held high: down 1 dB a reading to the floor, never under it */
    for (n = 0, last = q; n < 40; n++) {
        q = tx_alc_step(q, 100);
        CHECK(q <= last);
        CHECK(q >= TX_ALC_FLOOR);
        last = q;
    }
    CHECK_EQ(q, TX_ALC_FLOOR);
    q = tx_alc_step(TX_ALC_ONE, 100);
    CHECK(q > 29150 && q < 29250);      /* -1 dB */
    /* low again: back up, never over 1 */
    for (n = 0, q = TX_ALC_FLOOR, last = q; n < 2000; n++) {
        q = tx_alc_step(q, 0);
        CHECK(q >= last);
        CHECK(q <= TX_ALC_ONE);
        last = q;
    }
    CHECK_EQ(q, TX_ALC_ONE);
    printf("tx_alc: OFF; down 1 dB a high reading to -12 dB, up 0.1 dB a low one to 1\n");
    return check_done("test_tx_alc");
}
