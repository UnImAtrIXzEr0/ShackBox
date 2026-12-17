/* A PSK31 / PSK63 signal for the host tests and the simulator: see
 * psk_gen.h. The Varicode comes from app/psk_dec.c (psk_varicode); the
 * test checks that table's known values on its own. */
#include <math.h>
#include "psk_gen.h"
#include "psk_dec.h"

void psk_gen_init(struct psk_gen *g, int rate, double baud, double freq, double amp, const char *text,
                  int idle)
{
    *g = (struct psk_gen){ 0 };
    g->rate = rate;
    g->baud = baud;
    g->freq = freq;
    g->amp = amp;
    g->a = g->b = 1;
    g->text = text;
    g->idle = g->left = idle;
}

static int next_bit(struct psk_gen *g)
{
    for (;;) {
        if (g->left > 0) {
            g->left--;
            return 0;
        }
        if (g->nbits > 0)
            return g->code >> --g->nbits & 1;
        if (g->gap > 0) {
            g->gap--;
            return 0;
        }
        if (!g->text[g->at]) {           /* the end: idle, then again */
            g->at = 0;
            g->left = g->idle;
            continue;
        }
        g->code = psk_varicode((unsigned char)g->text[g->at++]);
        g->nbits = 0;
        while (g->code >> g->nbits)
            g->nbits++;
        g->gap = 2;
    }
}

double psk_gen_next(struct psk_gen *g)
{
    double c = cos(M_PI * g->u / 2), s;

    s = g->amp * (g->a * c * c + g->b * (1 - c * c)) * cos(g->ph);
    g->ph += 2 * M_PI * g->freq / g->rate;
    if (g->ph > 2 * M_PI)
        g->ph -= 2 * M_PI;
    g->freq += g->drift / g->rate;
    g->u += g->baud / g->rate;
    if (g->u >= 1) {
        g->u -= 1;
        g->a = g->b;
        g->b = next_bit(g) ? g->a : -g->a;
    }
    return s;
}
