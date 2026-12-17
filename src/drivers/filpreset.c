/* The receive filter's preset widths: see filpreset.h */
#include "filpreset.h"
#include "lib.h"
#include "passband.h"
#include "radio.h"

/* each group's widths, Hz, narrowest first (AM: the whole passband) */
static const uint16_t widths[FILP_GROUPS][FILP_MAX] = {
    [FILP_SSB]  = { 1800, 2100, 2400, 2700, 3000, 3600, 4500 },
    [FILP_CW]   = { 50, 100, 250, 500, 800, 1200 },
    [FILP_RTTY] = { 250, 350, 500, 2400 },
    [FILP_AM]   = { 3000, 6000, 9000, 10000, 12000 },
};

#define SSB_CENTRE 1500                 /* Hz: stock's 1.8k and 2.4k are centred there */

int filp_group(int mode)
{
    switch (mode) {
    case RADIO_LSB: case RADIO_USB: return FILP_SSB;
    case RADIO_CW: case RADIO_CWR:  return FILP_CW;
    case RADIO_RTTY:                return FILP_RTTY;
    case RADIO_AM:                  return FILP_AM;
    default:                        return -1;
    }
}

int filp_count(int mode)
{
    int g = filp_group(mode), n = 0;

    if (g < 0)
        return 0;
    while (n < FILP_MAX && widths[g][n])
        n++;
    return n;
}

int filp_width(int mode, int i)
{
    return i >= 0 && i < filp_count(mode) ? widths[filp_group(mode)][i] : 0;
}

int filp_find(int mode, int hz)
{
    for (int i = 0; i < filp_count(mode); i++)
        if (filp_width(mode, i) == hz)
            return i;
    return -1;
}

/* a 20 word: @flags' top 14 bits (the sideband's), edges @lo .. @hi Hz
 * (@lo a multiple of 12.5 Hz, @hi of 25) */
static uint32_t word20(uint32_t flags, int lo, int hi)
{
    int l = lo * 2 / 25 + 0x280;

    return (flags & 0xFFFC0000u) | (uint32_t)(l >> 8) << 16 | (uint32_t)(l & 0xFF) << 8 |
           (uint32_t)(hi / 25);
}

/* the whole width of a 20 / 21 word, Hz; 0 none */
static int width_of(uint32_t w)
{
    int lo, hi;

    return passband_edges(w, &lo, &hi) ? hi - lo : 0;
}

uint32_t filp_word(int mode, int i, const uint32_t stock[3])
{
    int hz = filp_width(mode, i), lo;
    uint32_t narrow = 0;

    if (!hz)
        return 0;
    for (int f = 0; f < 3; f++) {
        if (width_of(stock[f]) == hz)
            return stock[f];            /* a stock filter: its own word */
        if (stock[f] >> 24 == 0x21 && ((stock[f] >> 8) & 0xFFF))
            narrow = stock[f];          /* a narrow one: its centre */
    }
    switch (filp_group(mode)) {
    case FILP_SSB:
        lo = SSB_CENTRE - hz / 2;
        if (lo < 0)
            lo = 0;
        return word20(stock[0], lo, lo + hz);
    case FILP_CW:
    case FILP_RTTY:
        if (narrow && hz / 50 <= 0xFF)
            return (narrow & 0xFFFFFF00u) | (uint32_t)(hz / 50);
        return 0;
    case FILP_AM:
        return word20(stock[0], -hz / 2, hz / 2);
    default:
        return 0;
    }
}

int filp_slot_ok(int mode, int v)
{
    return v >= 0 && v <= filp_count(mode);
}

void filp_text(char *out, int size, int hz, int shift)
{
    int n;

    if (hz >= 1000)
        n = format(out, size, "%d.%dk", hz / 1000, hz % 1000 / 100);
    else
        n = format(out, size, "%d", hz);
    if (shift && n >= 0 && n < size)
        format(out + n, size - n, " %s%d", shift > 0 ? "+" : "", shift);   /* lib's format: no %+d */
}
