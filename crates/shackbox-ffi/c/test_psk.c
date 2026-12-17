/* Host check of the PSK C interface the way the ShackBox firmware would
 * call it: queue text, take the transmit audio, add a 30 Hz offset by
 * retuning the transmitter, and decode it with sbx_psk_rx_*.
 *   make -C crates/shackbox-ffi/c test */
#include <stdio.h>
#include <string.h>
#include "shackbox_psk.h"

int main(void)
{
    if (sbx_psk_rx_init(SBX_PSK31, 11025, 1000) == 0) return 1;   /* refused */
    if (sbx_psk_tx_send("x") != -1) return 2;                     /* not configured */
    const char *text = "CQ CQ DE W1BAW W1BAW K\n";
    static int16_t audio[12000 * 20];
    for (int mode = SBX_PSK31; mode <= SBX_PSK125; mode++) {
        if (sbx_psk_tx_config(mode, 12000, 1530, 8000)) return 3;
        if (sbx_psk_tx_send(text) != (int)strlen(text)) return 4;
        sbx_psk_tx_start();
        sbx_psk_tx_finish();
        long n = 6000;
        int got;
        while ((got = sbx_psk_tx_audio(audio + n, 480)) > 0) {
            n += got;
            if (n > (long)(sizeof audio / sizeof audio[0]) - 7000) return 5;
            if (got < 480) break;
        }
        if (sbx_psk_tx_active()) return 6;
        memset(audio + n, 0, 6000 * sizeof audio[0]);
        n += 6000;
        if (sbx_psk_rx_init(mode, 12000, 1500)) return 7;
        char out[64];
        int g = 0, open = 0;
        for (long i = 0; i < n; i += 400) {
            long m = n - i < 400 ? n - i : 400;
            sbx_psk_rx_push(audio + i, (int)m);
            open |= sbx_psk_rx_open();
            g += sbx_psk_rx_read(out + g, (int)sizeof out - 1 - g);
        }
        out[g] = 0;
        int afc = sbx_psk_rx_afc_dhz();
        if (strcmp(out, text) != 0 || !open || afc < 280 || afc > 320) {
            printf("FAIL psk mode %d: \"%s\" afc %d.%d Hz\n", mode, out, afc / 10, afc % 10);
            return 8;
        }
        printf("PASS psk mode %d: %d characters, AFC %d.%d Hz\n", mode, g, afc / 10, afc % 10);
    }
    return 0;
}
