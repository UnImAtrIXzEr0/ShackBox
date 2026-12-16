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
    uint8_t col[HELL_ROWS_MAX];
    int x, y, ink;

    /* a 7-row column: each row 2 pixels down, in both copies, 2 across */
    memset(px, 0x55, sizeof px);
    hell_strip_init(&s, px, W, LINES, 7);
    CHECK_EQ(s.h, LINES * HELL_LINE_H);
    CHECK_EQ(at(3, 5), 0);              /* cleared */
    for (int r = 0; r < 7; r++)
        col[r] = r == 0 || r == 6 ? 255 : 0;
    CHECK_EQ(hell_strip_put(&s, col, 0), 0);
    hell_strip_last(&s, &x, &y);
    CHECK_EQ(x, 0);
    CHECK_EQ(y, (LINES - 1) * HELL_LINE_H);
    CHECK_EQ(at(0, y), 255);            /* row 0, copy 1 */
    CHECK_EQ(at(1, y + 1), 255);
    CHECK_EQ(at(0, y + 2), 0);          /* row 1 */
    CHECK_EQ(at(0, y + 12), 255);       /* row 6 */
    CHECK_EQ(at(1, y + 13), 255);
    CHECK_EQ(at(0, y + HELL_COPY_H), 255);          /* copy 2, row 0 */
    CHECK_EQ(at(0, y + HELL_COPY_H + 13), 255);     /* copy 2, row 6 */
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
    CHECK_EQ(at(W - 1, y + 13), 255);
    y = (LINES - 1) * HELL_LINE_H;      /* the new bottom line: the new column only */
    CHECK_EQ(at(0, y), 0);
    CHECK_EQ(at(1, y + 6), 200);
    CHECK_EQ(at(1, y + 7), 200);
    CHECK_EQ(at(0, y + HELL_COPY_H + 6), 200);
    CHECK_EQ(at(2, y + 6), 0);

    /* 14 rows: one pixel each; changing the rows clears the picture */
    hell_strip_rows(&s, 14);
    CHECK_EQ(s.rows, 14);
    CHECK_EQ(s.x, 0);
    CHECK_EQ(at(0, (LINES - 2) * HELL_LINE_H), 0);
    for (int r = 0; r < 14; r++)
        col[r] = (uint8_t)(r * 10);
    hell_strip_put(&s, col, 0);
    y = (LINES - 1) * HELL_LINE_H;
    for (int r = 0; r < 14; r++) {
        CHECK_EQ(at(1, y + r), r * 10);
        CHECK_EQ(at(1, y + HELL_COPY_H + r), r * 10);
    }
    hell_strip_rows(&s, 14);            /* the same: kept */
    CHECK_EQ(at(1, y + 13), 130);
    hell_strip_clear(&s);
    CHECK_EQ(at(1, y + 13), 0);
    hell_strip_rows(&s, 3);             /* anything else: 7 */
    CHECK_EQ(s.rows, 7);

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
    return check_done("hell_strip");
}
