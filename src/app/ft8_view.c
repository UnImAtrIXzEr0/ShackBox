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

/* @a and @b the same text */
static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

int ft8_kind(const char *text, const char *mycall)
{
    char w[16];

    if (mycall[0])
        for (int n = 0; ft8_word(text, n, w, sizeof w); n++) {
            const char *c = w;
            int len = 0;

            while (w[len])
                len++;
            if (w[0] == '<' && len > 2 && w[len - 1] == '>') {
                w[len - 1] = 0;         /* <N0CALL>: the call in it */
                c = w + 1;
            }
            if (same(c, mycall))
                return FT8_ME;
        }
    return ft8_word(text, 0, w, sizeof w) && same(w, "CQ") ? FT8_CQ : FT8_PLAIN;
}

int ft8_msg_grid(const char *text, char *grid)
{
    char w[16];
    int n = 0;

    while (ft8_word(text, n, w, sizeof w))
        n++;
    if (n < 3 || !ft8_word(text, n - 1, w, sizeof w))
        return -1;                      /* "CALL GRID" alone is not one of FT8's */
    if (w[0] < 'A' || w[0] > 'R' || w[1] < 'A' || w[1] > 'R' || w[2] < '0' || w[2] > '9' ||
        w[3] < '0' || w[3] > '9' || w[4] || same(w, "RR73"))
        return -1;                      /* RR73 is a square in the Arctic, never sent as one */
    for (int i = 0; i < 5; i++)
        grid[i] = w[i];
    return 0;
}
