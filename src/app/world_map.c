/* The world map's pure parts: see world_map.h */
#include "world_map.h"
#include "lib.h"
#include "maiden.h"

#define DEG_Q30 18740330LL              /* pi / 180, Q30 */

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

int wmap_parse(const uint8_t *f, uint32_t n, uint8_t *px, struct wmap_info *info)
{
    uint32_t at, end, crc;
    int colours, x = 0, y = 0;

    if (n < WMAP_HEAD + 4)
        return WMAP_E_SHORT;
    if (memcmp(f, WMAP_MAGIC, 8))
        return WMAP_E_MAGIC;
    if (le16(f + 8) != WMAP_W || le16(f + 10) != WMAP_H)
        return WMAP_E_SIZE;
    colours = f[12];
    if (colours < 1 || colours > WMAP_COLOURS)
        return WMAP_E_PALETTE;
    if (n < WMAP_HEAD + 3u * colours + 4)
        return WMAP_E_SHORT;
    end = n - 4;
    crc = (uint32_t)f[end] | (uint32_t)f[end + 1] << 8 | (uint32_t)f[end + 2] << 16 | (uint32_t)f[end + 3] << 24;
    if (crc32(f, end) != crc)
        return WMAP_E_CRC;
    info->colours = colours;
    for (int i = 0; i < colours; i++)
        for (int k = 0; k < 3; k++)
            info->rgb[i][k] = f[WMAP_HEAD + 3 * i + k];
    at = WMAP_HEAD + 3u * colours;
    while (at < end && y < WMAP_H) {
        int c = f[at] >> 4, run = (f[at] & 15) + 1;

        at++;
        if (run == 16) {
            if (at >= end)
                return WMAP_E_DATA;
            run = 16 + f[at++];
        }
        if (c >= colours || x + run > WMAP_W)
            return WMAP_E_DATA;
        while (run--) {
            uint8_t *b = &px[(y * WMAP_W + x) >> 1];

            *b = x & 1 ? (uint8_t)((*b & 0x0F) | c << 4) : (uint8_t)((*b & 0xF0) | c);
            x++;
        }
        if (x == WMAP_W) {
            x = 0;
            y++;
        }
    }
    /* every pixel, and nothing after them */
    return y == WMAP_H && at == end ? WMAP_OK : WMAP_E_DATA;
}

const char *wmap_error(int e)
{
    switch (e) {
    case WMAP_OK:        return "WORLD.MAP: read";
    case WMAP_E_SHORT:   return "WORLD.MAP: too short";
    case WMAP_E_MAGIC:   return "WORLD.MAP: not a map file";
    case WMAP_E_SIZE:    return "WORLD.MAP: not 360 x 180";
    case WMAP_E_PALETTE: return "WORLD.MAP: bad colours";
    case WMAP_E_DATA:    return "WORLD.MAP: bad pixels";
    case WMAP_E_CRC:     return "WORLD.MAP: bad CRC";
    default:             return "WORLD.MAP: not read";
    }
}

void wmap_xy(int32_t lat_e6, int32_t lon_e6, int w, int h, int *x, int *y)
{
    int64_t px = ((int64_t)lon_e6 + 180000000) * w / 360000000;
    int64_t py = (90000000 - (int64_t)lat_e6) * h / 180000000;

    *x = px < 0 ? 0 : px >= w ? w - 1 : (int)px;
    *y = py < 0 ? 0 : py >= h ? h - 1 : (int)py;
}

int wmap_grid_xy(const char *grid, int w, int h, int *x, int *y)
{
    int32_t lat, lon;

    if (maiden_pos(grid, &lat, &lon))
        return -1;
    wmap_xy(lat, lon, w, h, x, y);
    return 0;
}

void wmap_centre(int x, int y, int w, int h, int32_t *lat_e6, int32_t *lon_e6)
{
    *lon_e6 = (int32_t)(((int64_t)2 * x + 1) * 180000000 / w - 180000000);
    *lat_e6 = (int32_t)(90000000 - ((int64_t)2 * y + 1) * 90000000 / h);
}

/* a Q30 value as Q15, rounded, kept to +-32767 */
static int16_t q15(int64_t v)
{
    v = (v + (1 << 14)) >> 15;
    return (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
}

/* @deg_e6 into -180..180 degrees, Q30 radians */
static int64_t angle(int64_t deg_e6)
{
    deg_e6 %= 360000000;
    if (deg_e6 > 180000000)
        deg_e6 -= 360000000;
    else if (deg_e6 < -180000000)
        deg_e6 += 360000000;
    return deg_e6 * DEG_Q30 / 1000000;
}

void wmap_shade_init(struct wmap_shade *t, const struct sun_pos *s)
{
    int64_t sd, cd, sl, cl, unused;

    maiden_sin_cos(angle(s->lat_e6), &sd, &cd);
    for (int y = 0; y < WMAP_H; y++) {
        int32_t lat, lon;

        wmap_centre(0, y, WMAP_W, WMAP_H, &lat, &lon);
        maiden_sin_cos(angle(lat), &sl, &cl);
        t->row_a[y] = q15(sl * sd >> 30);
        t->row_b[y] = q15(cl * cd >> 30);
    }
    for (int x = 0; x < WMAP_W; x++) {
        int32_t lat, lon;
        int64_t c;

        wmap_centre(x, 0, WMAP_W, WMAP_H, &lat, &lon);
        maiden_sin_cos(angle((int64_t)lon - s->lon_e6), &unused, &c);
        t->col_c[x] = q15(c);
    }
}
