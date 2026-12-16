/* The FT8 page's pure parts: see ft8_view.h */
#include "ft8_view.h"

void ft8_bar(int32_t utc_ms, int rx_state, int on_air, int width, struct ft8_bar *out)
{
    int32_t into;

    if (utc_ms < 0) {
        out->parity = -1;
        out->fill = 0;
        out->left_s = 0;
        out->colour = on_air ? FT8_BAR_TX : FT8_BAR_WAIT;
        return;
    }
    into = utc_ms % FT8_SLOT_MS;
    out->parity = (int)((uint32_t)utc_ms / FT8_SLOT_MS & 1u);
    out->fill = (int)(into * width / FT8_SLOT_MS);
    out->left_s = (int)((FT8_SLOT_MS - into + 999) / 1000);
    out->colour = on_air ? FT8_BAR_TX
                : rx_state == FT8_RX_LISTENING ? FT8_BAR_RX
                : rx_state == FT8_RX_DECODING ? FT8_BAR_DECODE
                : FT8_BAR_WAIT;
}
