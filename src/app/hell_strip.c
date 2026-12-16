/* The Hell page's picture and tuning: see hell_strip.h */
#include <string.h>
#include "hell_strip.h"

void hell_strip_init(struct hell_strip *s, uint8_t *px, int w, int lines, int rows)
{
    s->px = px;
    s->w = w;
    s->lines = lines;
    s->h = lines * HELL_LINE_H;
    s->rows = rows == HELL_ROWS_MAX ? HELL_ROWS_MAX : 7;
    hell_strip_clear(s);
}

void hell_strip_clear(struct hell_strip *s)
{
    memset(s->px, 0, (size_t)s->w * (size_t)s->h);
    s->x = 0;
}

void hell_strip_rows(struct hell_strip *s, int rows)
{
    rows = rows == HELL_ROWS_MAX ? HELL_ROWS_MAX : 7;
    if (rows != s->rows) {
        s->rows = rows;
        hell_strip_clear(s);
    }
}

int hell_strip_put(struct hell_strip *s, const uint8_t *col, int contrast)
{
    int moved = 0, per = HELL_COPY_H / s->rows, y0;

    if (s->x + HELL_COL_W > s->w) {     /* the bottom line full: all up one */
        size_t line = (size_t)s->w * HELL_LINE_H;

        memmove(s->px, s->px + line, (size_t)s->w * (size_t)s->h - line);
        memset(s->px + (size_t)s->w * (size_t)s->h - line, 0, line);
        s->x = 0;
        moved = 1;
    }
    y0 = (s->lines - 1) * HELL_LINE_H;
    for (int r = 0; r < s->rows; r++) {
        uint8_t g = hell_grey(col[r], contrast);

        for (int k = 0; k < per; k++)
            for (int copy = 0; copy < 2; copy++) {
                uint8_t *p = s->px + (size_t)(y0 + copy * HELL_COPY_H + r * per + k) * (size_t)s->w
                             + (size_t)s->x;

                for (int i = 0; i < HELL_COL_W; i++)
                    p[i] = g;
            }
    }
    s->x += HELL_COL_W;
    return moved;
}

void hell_strip_last(const struct hell_strip *s, int *x, int *y)
{
    *x = s->x >= HELL_COL_W ? s->x - HELL_COL_W : 0;
    *y = (s->lines - 1) * HELL_LINE_H;
}

uint8_t hell_grey(int level, int contrast)
{
    static const uint8_t lo[HELL_CONTRASTS] = { 0, 32, 64, 96 };
    int l, h;

    contrast = contrast < 0 ? 0 : contrast >= HELL_CONTRASTS ? HELL_CONTRASTS - 1 : contrast;
    l = lo[contrast];
    h = 255 - l;
    if (level <= l)
        return 0;
    if (level >= h)
        return 255;
    return (uint8_t)((level - l) * 255 / (h - l));
}

int hell_tone(int hz)
{
    hz = (hz + HELL_TONE_STEP / 2) / HELL_TONE_STEP * HELL_TONE_STEP;
    return hz < HELL_TONE_MIN ? HELL_TONE_MIN : hz > HELL_TONE_MAX ? HELL_TONE_MAX : hz;
}

int hell_tone_x(int hz, int w, int span_hz)
{
    int x = hz * w / span_hz;

    return x < 0 ? 0 : x >= w ? w - 1 : x;
}

int hell_x_tone(int x, int w, int span_hz)
{
    x = x < 0 ? 0 : x >= w ? w - 1 : x;
    return hell_tone((x * span_hz + w / 2) / w);
}
