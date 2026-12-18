/* Host check of the FT4 transmitter's C interface the way the ShackBox
 * firmware would call it (struct dv_mode's tx shape, 3 frequency samples a
 * call): a whole transmission, each symbol's middle read back as a tone,
 * the four Costas arrays found where the QEX 2020 layout puts them.
 * Nothing here keys anything.
 *   make -C crates/shackbox-ffi/c test   (needs Open705's src/modes/modes.h) */
#include <stdio.h>
#include <stdlib.h>
#include "modes.h"
#include "shackbox_ft4.h"

#define SYM_SAMPLES 1152   /* 48 ms at 24 kHz */
#define SYMBOLS 105

int main(void)
{
    static const int costas[4][4] = {{0, 1, 3, 2}, {1, 0, 2, 3}, {2, 3, 1, 0}, {3, 2, 0, 1}};
    static const int sync_at[4] = {1, 34, 67, 100};
    int16_t out[LINK_TX_PER];

    sbx_ft4_tx_stop();
    sbx_ft4_tx_start();                          /* no message: nothing */
    if (sbx_ft4_tx_pending() || sbx_ft4_tx_sample(0, out))
        return 1;
    if (sbx_ft4_set_message("THIS TEXT IS WAY TOO LONG FOR FT4") == 0)
        return 2;
    if (sbx_ft4_set_message("CQ N0XYZ FN42"))
        return 3;
    sbx_ft4_set_offset_hz(1000);
    sbx_ft4_tx_start();
    long n = 0, sum = 0;
    int got = 0, off = 0, tone[SYMBOLS];
    while (sbx_ft4_tx_sample(0, out)) {
        for (int i = 0; i < LINK_TX_PER; i++, n++) {
            if (n % SYM_SAMPLES >= SYM_SAMPLES / 2 - 50 && n % SYM_SAMPLES < SYM_SAMPLES / 2 + 50)
                sum += out[i];
            if ((n + 1) % SYM_SAMPLES == 0) {
                double hz = (sum / 100.0) * LINK_DEV_FULL / 32768.0 - 1000.0;
                double t = hz / (12000.0 / 576.0);
                int k = (int)(t + 0.5);
                if (k < 0 || k > 3 || abs((int)((t - k) * 100)) > 10) off++;
                if (got < SYMBOLS) tone[got] = k;
                got++;
                sum = 0;
            }
        }
    }
    sbx_ft4_tx_stop();
    printf("%ld frequency samples, %d symbols, %.2f s, %d off a tone\n", n, got, n / (double)LINK_RATE, off);
    if (got != SYMBOLS || n != (long)SYMBOLS * SYM_SAMPLES || off || sbx_ft4_symbols_sent() != SYMBOLS)
        return 4;
    if (tone[0] != 0 || tone[SYMBOLS - 1] != 0)
        return 5;                                /* the ramp symbols */
    for (int b = 0; b < 4; b++)
        for (int j = 0; j < 4; j++)
            if (tone[sync_at[b] + j] != costas[b][j])
                return 6;
    if (sbx_ft4_tx_pending() || sbx_ft4_tx_sample(0, out))
        return 7;
    for (uint32_t ms = 0; ms < 60000; ms += 1234)
        if (sbx_ft4_ms_to_cycle(ms) >= 7500 || (ms + sbx_ft4_ms_to_cycle(ms)) % 7500)
            return 8;
    puts("PASS");
    return 0;
}
