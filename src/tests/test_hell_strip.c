/* hell_strip.c: the Hell page's picture (columns twice over, lines moving
 * up), its contrast, and the tone on the waterfall */
#include "host.h"
#include "../app/hell_strip.c"

#define W     10                        /* 5 columns a line */
#define LINES 3

static uint8_t px[HELL_STRIP_BYTES(W, LINES)];

static int at(int x, int y)
{
    return px[y * W + x];
}

int main(void)
{
    struct hell_strip s;
    uint8_t col[HELL_ROWS];
    int x, y, ink;

    /* a column: each of its 14 slots 2 pixels down, in both copies, 2 across */
    memset(px, 0x55, sizeof px);
    hell_strip_init(&s, px, W, LINES);
    CHECK_EQ(s.h, LINES * HELL_LINE_H);
    CHECK_EQ(HELL_COPY_H, 28);
    CHECK_EQ(at(3, 5), 0);              /* cleared */
    for (int r = 0; r < HELL_ROWS; r++)
        col[r] = r == 0 || r == 13 ? 255 : 0;
    CHECK_EQ(hell_strip_put(&s, col, 0), 0);
    hell_strip_last(&s, &x, &y);
    CHECK_EQ(x, 0);
    CHECK_EQ(y, (LINES - 1) * HELL_LINE_H);
    CHECK_EQ(at(0, y), 255);            /* slot 0 (the top), copy 1 */
    CHECK_EQ(at(1, y + 1), 255);
    CHECK_EQ(at(0, y + 2), 0);          /* slot 1 */
    CHECK_EQ(at(0, y + 25), 0);         /* slot 12 */
    CHECK_EQ(at(0, y + 26), 255);       /* slot 13 */
    CHECK_EQ(at(1, y + 27), 255);
    CHECK_EQ(at(0, y + HELL_COPY_H), 255);          /* copy 2, slot 0 */
    CHECK_EQ(at(0, y + HELL_COPY_H + 27), 255);     /* copy 2, slot 13 */
    CHECK_EQ(at(0, y + 2 * HELL_COPY_H), 0);        /* the gap */
    CHECK_EQ(at(2, y), 0);              /* the next column's place */
    ink = 0;
    for (int i = 0; i < W * (LINES - 1) * HELL_LINE_H; i++)
        ink |= px[i];
    CHECK_EQ(ink, 0);                   /* the lines above untouched */

    /* the line fills; the sixth column moves everything up one line */
    for (int i = 1; i < W / HELL_COL_W; i++)
        CHECK_EQ(hell_strip_put(&s, col, 0), 0);
    hell_strip_last(&s, &x, &y);
    CHECK_EQ(x, W - HELL_COL_W);
    memset(col, 0, sizeof col);
    col[3] = 200;
    CHECK_EQ(hell_strip_put(&s, col, 0), 1);
    hell_strip_last(&s, &x, &y);
    CHECK_EQ(x, 0);
    y = (LINES - 2) * HELL_LINE_H;      /* the old bottom line, now one up */
    CHECK_EQ(at(0, y), 255);
    CHECK_EQ(at(W - 1, y + 27), 255);
    y = (LINES - 1) * HELL_LINE_H;      /* the new bottom line: the new column only */
    CHECK_EQ(at(0, y), 0);
    CHECK_EQ(at(1, y + 6), 200);
    CHECK_EQ(at(1, y + 7), 200);
    CHECK_EQ(at(1, y + 8), 0);
    CHECK_EQ(at(0, y + HELL_COPY_H + 6), 200);
    CHECK_EQ(at(2, y + 6), 0);

    /* grey levels as they come, each slot in its place */
    for (int r = 0; r < HELL_ROWS; r++)
        col[r] = (uint8_t)(r * 10);
    hell_strip_put(&s, col, 0);
    for (int r = 0; r < HELL_ROWS; r++) {
        CHECK_EQ(at(3, y + 2 * r + 1), r * 10);
        CHECK_EQ(at(3, y + HELL_COPY_H + 2 * r), r * 10);
    }
    hell_strip_clear(&s);
    CHECK_EQ(at(3, y + 27), 0);
    CHECK_EQ(s.x, 0);

    /* contrast */
    CHECK_EQ(hell_grey(0, 0), 0);
    CHECK_EQ(hell_grey(128, 0), 128);
    CHECK_EQ(hell_grey(255, 0), 255);
    CHECK_EQ(hell_grey(32, 1), 0);
    CHECK_EQ(hell_grey(223, 1), 255);
    CHECK_EQ(hell_grey(128, 1), (128 - 32) * 255 / (223 - 32));
    CHECK_EQ(hell_grey(96, 3), 0);
    CHECK_EQ(hell_grey(159, 3), 255);
    CHECK(hell_grey(120, 3) > 0 && hell_grey(120, 3) < 255);
    CHECK_EQ(hell_grey(200, 9), hell_grey(200, HELL_CONTRASTS - 1));
    CHECK_EQ(hell_grey(10, -1), 10);
    for (int c = 0; c < HELL_CONTRASTS; c++)
        for (int l = 1; l < 256; l++)
            CHECK(hell_grey(l, c) >= hell_grey(l - 1, c));

    /* the tone */
    CHECK_EQ(hell_tone(980), 980);
    CHECK_EQ(hell_tone(984), 980);
    CHECK_EQ(hell_tone(985), 990);
    CHECK_EQ(hell_tone(100), HELL_TONE_MIN);
    CHECK_EQ(hell_tone(-50), HELL_TONE_MIN);
    CHECK_EQ(hell_tone(5000), HELL_TONE_MAX);
    CHECK_EQ(hell_tone_x(980, 384, 3000), 125);
    CHECK_EQ(hell_tone_x(0, 384, 3000), 0);
    CHECK_EQ(hell_tone_x(3000, 384, 3000), 383);
    CHECK_EQ(hell_x_tone(125, 384, 3000), 980);
    CHECK_EQ(hell_x_tone(192, 384, 3000), 1500);
    CHECK_EQ(hell_x_tone(-4, 384, 3000), HELL_TONE_MIN);
    CHECK_EQ(hell_x_tone(999, 384, 3000), HELL_TONE_MAX);
    for (int hz = HELL_TONE_MIN; hz <= HELL_TONE_MAX; hz += 10) {
        int back = hell_x_tone(hell_tone_x(hz, 384, 3000), 384, 3000);

        CHECK(back - hz <= 10 && hz - back <= 10);  /* a pixel is 7.8 Hz */
    }
    /* FSK: the touched line and the one a shift above or below */
    {
        int16_t db[64];

        for (int i = 0; i < 64; i++)
            db[i] = -900;
        db[20] = db[36] = -300;         /* lines at bins 20 and 36 */
        CHECK_EQ(hell_pair_low(db, 64, 20, 16), 20);  /* the lower touched */
        CHECK_EQ(hell_pair_low(db, 64, 36, 16), 20);  /* the upper touched */
        CHECK_EQ(hell_pair_low(db, 64, 10, 16), 10);  /* nothing either side: as touched */
        CHECK_EQ(hell_pair_low(db, 64, 60, 16), 44);  /* nothing above the top: the upper */
        CHECK_EQ(hell_pair_low(db, 64, 2, 16), 2);    /* nothing below the bottom: the lower */
    }
    return check_done("hell_strip");
}
