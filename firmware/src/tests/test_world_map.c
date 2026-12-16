/* world_map.c: the map file's reader (good files read, bad and truncated
 * ones refused), the projection, and day and night on the map */
#include "host.h"
#include "../app/maiden.c"
#include "../app/sun.c"
#include "../app/world_map.c"

static uint8_t file[WMAP_MAX], px[WMAP_BYTES];
static struct wmap_info info;
static uint32_t len;

static void put16(uint8_t *p, int v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void add_crc(void)
{
    uint32_t c = crc32(file, len);

    for (int i = 0; i < 4; i++)
        file[len++] = (uint8_t)(c >> 8 * i);
}

/* a map file: three colours, every row sea (0) with land (1) from x 100
 * to 199 on rows 40..139 and colour 2 at x 359 of row 0 */
static void make(void)
{
    memset(file, 0, sizeof file);
    memcpy(file, WMAP_MAGIC, 8);
    put16(file + 8, WMAP_W);
    put16(file + 10, WMAP_H);
    file[12] = 3;
    len = WMAP_HEAD;
    for (int i = 0; i < 9; i++)
        file[len++] = (uint8_t)(i * 20);
    for (int y = 0; y < WMAP_H; y++) {
        /* runs: (colour, length) */
        int runs[4][2], n = 0;

        if (y == 0) {
            runs[n][0] = 0; runs[n++][1] = 359;
            runs[n][0] = 2; runs[n++][1] = 1;
        } else if (y >= 40 && y < 140) {
            runs[n][0] = 0; runs[n++][1] = 100;
            runs[n][0] = 1; runs[n++][1] = 100;
            runs[n][0] = 0; runs[n++][1] = 160;
        } else {
            runs[n][0] = 0; runs[n++][1] = 360;
        }
        for (int r = 0; r < n; r++) {
            int left = runs[r][1];

            while (left > 0) {
                int k = left > 271 ? 271 : left;

                if (k < 16) {
                    file[len++] = (uint8_t)(runs[r][0] << 4 | (k - 1));
                } else {
                    file[len++] = (uint8_t)(runs[r][0] << 4 | 15);
                    file[len++] = (uint8_t)(k - 16);
                }
                left -= k;
            }
        }
    }
    add_crc();
}

/* the file changed at @at to @v, its CRC made right again */
static int poke(uint32_t at, uint8_t v)
{
    make();
    len -= 4;
    file[at] = v;
    add_crc();
    return wmap_parse(file, len, px, &info);
}

int main(void)
{
    int x, y;
    uint32_t good;

    /* a good file */
    make();
    good = len;
    CHECK_EQ(wmap_parse(file, len, px, &info), WMAP_OK);
    CHECK_EQ(info.colours, 3);
    CHECK_EQ(info.rgb[1][0], 60);
    CHECK_EQ(info.rgb[2][2], 160);
    CHECK_EQ(wmap_px(px, 0, 0), 0);
    CHECK_EQ(wmap_px(px, 358, 0), 0);
    CHECK_EQ(wmap_px(px, 359, 0), 2);
    CHECK_EQ(wmap_px(px, 99, 40), 0);
    CHECK_EQ(wmap_px(px, 100, 40), 1);
    CHECK_EQ(wmap_px(px, 199, 139), 1);
    CHECK_EQ(wmap_px(px, 200, 139), 0);
    CHECK_EQ(wmap_px(px, 150, 140), 0);
    CHECK_EQ(wmap_px(px, 359, 179), 0);

    /* truncated: every length short of the whole is refused */
    {
        int refused = 0;

        for (uint32_t n = 0; n < good; n++)
            refused += wmap_parse(file, n, px, &info) != WMAP_OK;
        CHECK_EQ(refused, (int)good);
    }
    CHECK_EQ(wmap_parse(file, 0, px, &info), WMAP_E_SHORT);
    CHECK_EQ(wmap_parse(file, 19, px, &info), WMAP_E_SHORT);
    CHECK_EQ(wmap_parse(file, good - 1, px, &info), WMAP_E_CRC);
    /* cut short with a right CRC: the pixels do not fill the map */
    make();
    len -= 4 + 1;
    add_crc();
    CHECK_EQ(wmap_parse(file, len, px, &info), WMAP_E_DATA);
    /* a byte more, CRC right: refused too */
    make();
    len -= 4;
    file[len++] = 0x00;
    add_crc();
    CHECK_EQ(wmap_parse(file, len, px, &info), WMAP_E_DATA);
    /* a byte changed: the CRC */
    make();
    file[100] ^= 1;
    CHECK_EQ(wmap_parse(file, len, px, &info), WMAP_E_CRC);
    /* not a map, another size, no colours or too many */
    CHECK_EQ(poke(0, 'X'), WMAP_E_MAGIC);
    CHECK_EQ(poke(8, 0x67), WMAP_E_SIZE);          /* 359 wide */
    CHECK_EQ(poke(11, 1), WMAP_E_SIZE);            /* 436 high */
    CHECK_EQ(poke(12, 0), WMAP_E_PALETTE);
    CHECK_EQ(poke(12, 17), WMAP_E_PALETTE);
    /* a colour past the palette: the first run made colour 3 */
    CHECK_EQ(poke(WMAP_HEAD + 9, 0x3F), WMAP_E_DATA);
    /* a run past its row: row 0 is runs of 271, 88 and 1; the 88 made 271 */
    {
        int r = poke(WMAP_HEAD + 9 + 3, 255);     /* 271, then 271 more: past 360 */

        CHECK(r == WMAP_E_DATA);
    }
    /* the run's second byte missing at the very end */
    make();
    len -= 4;
    len--;                                          /* the last run (a long one) lost its length */
    add_crc();
    CHECK_EQ(wmap_parse(file, len, px, &info), WMAP_E_DATA);
    CHECK_STR(wmap_error(WMAP_E_CRC), "WORLD.MAP: bad CRC");

    /* the projection: a degree a pixel, kept on the map */
    wmap_xy(0, 0, WMAP_W, WMAP_H, &x, &y);
    CHECK_EQ(x, 180);
    CHECK_EQ(y, 90);
    wmap_xy(90000000, -180000000, WMAP_W, WMAP_H, &x, &y);
    CHECK_EQ(x, 0);
    CHECK_EQ(y, 0);
    wmap_xy(-90000000, 180000000, WMAP_W, WMAP_H, &x, &y);
    CHECK_EQ(x, 359);
    CHECK_EQ(y, 179);
    wmap_xy(41500000, -73000000, WMAP_W, WMAP_H, &x, &y);     /* FN31's middle */
    CHECK_EQ(x, 107);
    CHECK_EQ(y, 48);
    wmap_xy(-33870000, 151210000, WMAP_W, WMAP_H, &x, &y);    /* Sydney */
    CHECK_EQ(x, 331);
    CHECK_EQ(y, 123);
    wmap_xy(51500000, -100000, 720, 360, &x, &y);             /* London, half a degree a pixel */
    CHECK_EQ(x, 359);
    CHECK_EQ(y, 77);
    wmap_xy(95000000, 200000000, WMAP_W, WMAP_H, &x, &y);     /* past the edges: kept on */
    CHECK_EQ(x, 359);
    CHECK_EQ(y, 0);
    CHECK_EQ(wmap_grid_xy("FN31", WMAP_W, WMAP_H, &x, &y), 0);
    CHECK_EQ(x, 107);
    CHECK_EQ(y, 48);
    CHECK_EQ(wmap_grid_xy("JO31", WMAP_W, WMAP_H, &x, &y), 0);    /* 7 E, 51.5 N */
    CHECK_EQ(x, 187);
    CHECK_EQ(y, 38);
    CHECK_EQ(wmap_grid_xy("RR99xx", WMAP_W, WMAP_H, &x, &y), 0);
    CHECK_EQ(x, 359);
    CHECK_EQ(y, 0);
    CHECK_EQ(wmap_grid_xy("AA00", WMAP_W, WMAP_H, &x, &y), 0);
    CHECK_EQ(x, 1);
    CHECK_EQ(y, 179);
    CHECK_EQ(wmap_grid_xy("RR73", WMAP_W, WMAP_H, &x, &y), 0);    /* FT8's RR73 is a locator too */
    CHECK_EQ(wmap_grid_xy("FN3", WMAP_W, WMAP_H, &x, &y), -1);
    CHECK_EQ(wmap_grid_xy("", WMAP_W, WMAP_H, &x, &y), -1);
    {
        int32_t lat, lon;

        wmap_centre(0, 0, WMAP_W, WMAP_H, &lat, &lon);
        CHECK_EQ(lat, 89500000);
        CHECK_EQ(lon, -179500000);
        wmap_centre(359, 179, WMAP_W, WMAP_H, &lat, &lon);
        CHECK_EQ(lat, -89500000);
        CHECK_EQ(lon, 179500000);
        /* a pixel's middle goes back to that pixel */
        wmap_centre(123, 45, WMAP_W, WMAP_H, &lat, &lon);
        wmap_xy(lat, lon, WMAP_W, WMAP_H, &x, &y);
        CHECK_EQ(x, 123);
        CHECK_EQ(y, 45);
    }

    /* day and night: the sun over (0, 0) at the March equinox, 12:00 UTC:
     * day over 90 W..90 E, night beyond, the gray line a few degrees wide
     * on 90 E and 90 W at the equator; everything agrees with sun_level of
     * sun_sin_elev */
    {
        static struct wmap_shade t;
        struct sun_pos s = { 0, 0, 0 };
        int bad = 0, civil = 0;

        wmap_shade_init(&t, &s);
        CHECK_EQ(wmap_shade_at(&t, 180, 90), SUN_DAY);
        CHECK_EQ(wmap_shade_at(&t, 0, 90), SUN_NIGHT);
        CHECK_EQ(wmap_shade_at(&t, 268, 90), SUN_DAY);        /* 88.5 E */
        CHECK_EQ(wmap_shade_at(&t, 272, 90), SUN_CIVIL);      /* 92.5 E */
        CHECK_EQ(wmap_shade_at(&t, 280, 90), SUN_NAUTICAL);   /* 100.5 E */
        CHECK_EQ(wmap_shade_at(&t, 290, 90), SUN_NIGHT);
        CHECK_EQ(wmap_shade_at(&t, 87, 90), SUN_CIVIL);       /* 92.5 W */
        /* the June solstice, 12:00 UTC: the north pole in daylight, the south in night */
        CHECK_EQ(sun_subsolar(2025, 6, 21, 43200, &s), 0);
        wmap_shade_init(&t, &s);
        CHECK_EQ(wmap_shade_at(&t, 0, 0), SUN_DAY);
        CHECK_EQ(wmap_shade_at(&t, 180, 0), SUN_DAY);
        CHECK_EQ(wmap_shade_at(&t, 0, 179), SUN_NIGHT);
        CHECK_EQ(wmap_shade_at(&t, 180, 179), SUN_NIGHT);
        /* every pixel as sun.c says (a pixel on a level's edge may differ by rounding) */
        for (y = 0; y < WMAP_H; y++)
            for (x = 0; x < WMAP_W; x++) {
                int32_t lat, lon, e;
                int got = wmap_shade_at(&t, x, y), want;

                wmap_centre(x, y, WMAP_W, WMAP_H, &lat, &lon);
                e = sun_sin_elev(&s, lat, lon);
                want = sun_level(e);
                civil += got == SUN_CIVIL;
                if (got != want && sun_level(e + 200000) == want && sun_level(e - 200000) == want)
                    bad++;
            }
        CHECK_EQ(bad, 0);
        CHECK(civil > 360 && civil < 360 * 12);         /* a band round the globe, some degrees wide */
    }

    return check_done("test_world_map");
}
