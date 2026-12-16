/* The world map's pure parts (world_map.c), without the card, the RTOS
 * or LVGL, so the host tests run them: the map file's reader, the
 * projection (a place or a locator to a pixel) and the day / gray line /
 * night of each pixel.
 *
 * The projection is equirectangular, a degree a pixel: WMAP_W x WMAP_H,
 * x 0 at 180 W, y 0 at 90 N; pixel (x, y) covers longitudes
 * x - 180 .. x - 179 and latitudes 90 - y .. 89 - y.
 *
 * The map file, \IC-705\WORLD.MAP (made by tools/mkworldmap.py from
 * Natural Earth's public-domain 1:110m countries; docs/PROVENANCE.md),
 * little endian:
 *   0  8  "SBWMAP1\n"
 *   8  2  width   (WMAP_W)
 *  10  2  height  (WMAP_H)
 *  12  1  colours, 1..16
 *  13  3  0
 *  16  3n the colours, R G B each
 *  ..     the pixels, a row at a time from the top, as runs that never
 *         cross the end of a row: a byte, its high nibble the colour and
 *         its low nibble L: L + 1 pixels (1..15) when L < 15, else
 *         16 + the next byte (16..271)
 *  end 4  CRC-32 (zlib's) of every byte before it
 * Anything else is refused: a short or long file, another size, a run
 * past its row, a colour past the palette, a wrong CRC. */
#ifndef WORLD_MAP_H
#define WORLD_MAP_H

#include <stdint.h>
#include "sun.h"

#define WMAP_W      360
#define WMAP_H      180
#define WMAP_BYTES  (WMAP_W * WMAP_H / 2)       /* the pixels, two to a byte */
#define WMAP_FILE   "WORLD.MAP"
#define WMAP_MAGIC  "SBWMAP1\n"
#define WMAP_HEAD   16
#define WMAP_MAX    (64 * 1024)                 /* a longer file is refused unread */
#define WMAP_COLOURS 16

enum {
    WMAP_OK = 0,
    WMAP_E_SHORT = -1,                  /* shorter than its header, palette and CRC */
    WMAP_E_MAGIC = -2,                  /* not a map file */
    WMAP_E_SIZE = -3,                   /* not WMAP_W x WMAP_H */
    WMAP_E_PALETTE = -4,                /* 0 or more than 16 colours */
    WMAP_E_DATA = -5,                   /* runs that do not fill the map exactly, a colour past the palette */
    WMAP_E_CRC = -6,
};

struct wmap_info {
    int colours;
    uint8_t rgb[WMAP_COLOURS][3];
};

/* @n bytes of a map file at @f into @px (WMAP_BYTES: pixel (x, y) in
 * byte (y * WMAP_W + x) / 2, the even x in the low nibble) and @info:
 * WMAP_OK, or a WMAP_E_ code (@px then not to be used) */
int wmap_parse(const uint8_t *f, uint32_t n, uint8_t *px, struct wmap_info *info);
/* the colour of pixel (@x, @y) */
static inline int wmap_px(const uint8_t *px, int x, int y)
{
    uint8_t b = px[(y * WMAP_W + x) >> 1];

    return x & 1 ? b >> 4 : b & 15;
}
/* "WORLD.MAP: bad CRC" and so on, for the page */
const char *wmap_error(int e);

/* the pixel of a place (degrees x 10^6, north and east positive) on a map
 * @w x @h pixels, kept on it (the poles and 180 E on the last row and
 * column) */
void wmap_xy(int32_t lat_e6, int32_t lon_e6, int w, int h, int *x, int *y);
/* the pixel of a locator's middle ("FN31", "FN31pr"): 0, or -1 */
int wmap_grid_xy(const char *grid, int w, int h, int *x, int *y);
/* the middle of pixel (@x, @y)'s area, degrees x 10^6 */
void wmap_centre(int x, int y, int w, int h, int32_t *lat_e6, int32_t *lon_e6);

/* Day and night: the sine of the sun's elevation at a pixel's middle is
 * row_a[y] + row_b[y] x col_c[x] (sin lat sin dec + cos lat cos dec
 * cos(lon - sun's lon)), each Q15, so a whole map is a multiply a pixel. */
struct wmap_shade {
    int16_t row_a[WMAP_H], row_b[WMAP_H];
    int16_t col_c[WMAP_W];
};
void wmap_shade_init(struct wmap_shade *t, const struct sun_pos *s);
/* SUN_DAY .. SUN_NIGHT (sun.h) at pixel (@x, @y) */
static inline int wmap_shade_at(const struct wmap_shade *t, int x, int y)
{
    int32_t v = (int32_t)t->row_a[y] * 32768 + (int32_t)t->row_b[y] * t->col_c[x];

    return sun_level(v);
}

#endif
