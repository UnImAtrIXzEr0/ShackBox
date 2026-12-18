/* Host check of the CW sidetone C interface the way the ShackBox firmware
 * would call it for the start-up greeting: 12 kHz audio in blocks until it
 * goes quiet, with the transmit keyer left idle throughout.
 *   make -C crates/shackbox-ffi/c test */
#include <stdio.h>
#include <stdlib.h>
#include "shackbox_cw.h"

int main(void)
{
    short buf[240];
    if (sbx_cw_sidetone_start(44100, 700, 20, 8000) != -1) { printf("FAIL sidetone: 44.1 kHz accepted\n"); return 1; }
    if (sbx_cw_sidetone_start(12000, 700, 20, 8000) != 0) { printf("FAIL sidetone: start\n"); return 2; }
    if (sbx_cw_sidetone_send("MERRY CHRISTMAS 73") != 18) { printf("FAIL sidetone: send\n"); return 3; }
    long total = 0;
    int peak = 0;
    for (;;) {
        int n = sbx_cw_sidetone_read(buf, 240);
        if (n < 0) { printf("FAIL sidetone: read\n"); return 4; }
        for (int i = 0; i < 240; i++) if (abs(buf[i]) > peak) peak = abs(buf[i]);
        total += n;
        if (sbx_cw_busy() || sbx_cw_ptt()) { printf("FAIL sidetone: transmit keyer moved\n"); return 5; }
        if (n < 240) break;
    }
    /* 170 dits of 60 ms = 10.2 s = 122400 samples at 12 kHz. */
    if (total < 122400 - 600 || total > 122400 + 600) { printf("FAIL sidetone: %ld samples\n", total); return 6; }
    if (peak < 7900 || peak > 8000) { printf("FAIL sidetone: peak %d\n", peak); return 7; }
    if (sbx_cw_sidetone_busy()) { printf("FAIL sidetone: still busy\n"); return 8; }
    printf("PASS sidetone: \"MERRY CHRISTMAS 73\" %ld samples (%.2f s) at 12 kHz, peak %d, transmit keyer idle\n", total, total / 12000.0, peak);
    return 0;
}
