/* Host check of the RTTY C interface the way the Shackbox firmware would call it: send
 * text through dv_rtty.tx_sample, FM-modulate the frequency samples, and
 * decode the result with sbx_rtty_rx_*.
 *   make -C crates/shackbox-ffi/c test   (needs Open705's src/modes/modes.h) */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "modes.h"
#include "shackbox_rtty.h"

extern const struct dv_mode dv_rtty;

int main(void)
{
    if (sbx_rtty_rx_init(12000, 9, 2125, 170, 0) == 0) return 1;      /* refused */
    if (sbx_rtty_rx_init(12000, 0, 2125, 170, 0)) return 2;
    if (sbx_rtty_tx_config(0, 1125, 170, 0)) return 3;
    const char *text = "RYRY DE W1BAW 599 73\r\n";
    if (sbx_rtty_tx_send(text) != (int)strlen(text)) return 4;

    static int16_t audio[12000 * 12];
    long n = 12000;                                 /* 1 s of silence first */
    double phase = 0;
    long k = 0;
    int16_t out[LINK_TX_PER];
    dv_rtty.tx_start();
    while (dv_rtty.tx_sample(0, out)) {
        for (int i = 0; i < LINK_TX_PER; i++, k++) {
            phase += 2 * 3.14159265358979323846 * (1000.0 + out[i] * 4000.0 / 32768.0) / 24000.0;
            if (k % 2 == 0 && n < (long)(sizeof audio / sizeof audio[0]) - 6000)
                audio[n++] = (int16_t)(3000 * sin(phase));
        }
    }
    n += 6000;
    char got[64];
    int g = 0;
    for (long i = 0; i < n; i += 500) {
        long m = n - i < 500 ? n - i : 500;
        sbx_rtty_rx_push(audio + i, (int)m);
        g += sbx_rtty_rx_read(got + g, (int)sizeof got - 1 - g);
    }
    got[g] = 0;
    if (strcmp(got, text) != 0) {
        printf("FAIL: sent \"%s\" got \"%s\"\n", text, got);
        return 5;
    }
    printf("PASS rtty: %d characters through the C interface\n", g);
    return 0;
}
