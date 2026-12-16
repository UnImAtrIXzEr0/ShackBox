/* The FT8 page's pure parts: see ft8_view.h */
#include "ft8_view.h"

void ft8_bar(int32_t utc_ms, int rx_state, int on_air, int width, struct ft8_bar *out)
{
    ft8_bar_ms(utc_ms, FT8_SLOT_MS, rx_state, on_air, width, out);
}

void ft8_bar_ms(int32_t utc_ms, int slot_ms, int rx_state, int on_air, int width, struct ft8_bar *out)
{
    int32_t into;

    if (utc_ms < 0) {
        out->parity = -1;
        out->fill = 0;
        out->left_s = 0;
        out->colour = on_air ? FT8_BAR_TX : FT8_BAR_WAIT;
        return;
    }
    into = utc_ms % slot_ms;
    out->parity = (int)((uint32_t)utc_ms / (uint32_t)slot_ms & 1u);
    out->fill = (int)(into * width / slot_ms);
    out->left_s = (int)((slot_ms - into + 999) / 1000);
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

int ft8_hz_x(int hz, int width)
{
    int x = hz * width / FT8_WF_HZ;

    return x < 0 ? 0 : x > width - 1 ? width - 1 : x;
}

void ft8_bracket(int hz, int width, int edge, int *x, int *w)
{
    int x0 = hz * width / FT8_WF_HZ, x1 = (hz + FT8_SIG_HZ) * width / FT8_WF_HZ;

    if (x1 - x0 < 2)                    /* a narrow waterfall: still a gap inside */
        x1 = x0 + 2;
    x0 -= edge;
    x1 += edge;
    if (x1 - x0 > width) {
        x0 = 0;
        x1 = width;
    }
    if (x0 < 0) {
        x1 -= x0;
        x0 = 0;
    }
    if (x1 > width) {
        x0 -= x1 - width;
        x1 = width;
    }
    *x = x0;
    *w = x1 - x0;
}

int ft8_labels(int n, const int *cx, const int *w, const int *rank, int width, int lanes, int gap,
               int *x, int *lane)
{
    int placed = 0;

    for (int i = 0; i < n; i++)
        lane[i] = -2;                   /* not tried yet */
    for (int k = 0; k < n; k++) {
        int i = -1;

        for (int j = 0; j < n; j++)     /* the highest rank not tried */
            if (lane[j] == -2 && (i < 0 || rank[j] > rank[i]))
                i = j;
        x[i] = cx[i] - w[i] / 2;
        if (x[i] > width - w[i])
            x[i] = width - w[i];
        if (x[i] < 0)
            x[i] = 0;
        lane[i] = -1;
        for (int l = 0; l < lanes && lane[i] < 0; l++) {
            int clear = 1;

            for (int j = 0; j < n && clear; j++)
                if (lane[j] == l && x[i] < x[j] + w[j] + gap && x[j] < x[i] + w[i] + gap)
                    clear = 0;
            if (clear)
                lane[i] = l;
        }
        placed += lane[i] >= 0;
    }
    return placed;
}
