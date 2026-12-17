/* The Hell page's picture and tuning, without LVGL or the RTOS (hell_strip.c),
 * for the host tests.
 *
 * The picture is a grey (L8) image of text lines, each a strip of received
 * columns drawn left to right. A column (14 slots: the 14 x 7 Feld field's
 * half pixels) is drawn twice, one copy over the other, as Hell receivers
 * show it: where the column's start is not where the sender's is, or the
 * clocks differ and the text slants, one of the two copies still reads
 * whole. When the bottom line is full every line moves up one and the
 * bottom one starts again, empty. A column is HELL_COL_W pixels wide and a
 * copy HELL_COPY_H high: 2 pixels a slot.
 *
 * The receiver gives grey levels 0 (no tone) .. 255 (tone); the contrast
 * stretches a band of them to the whole 0..255 (ink white on black). */
#ifndef HELL_STRIP_H
#define HELL_STRIP_H

#include <stdint.h>

#define HELL_ROWS    14                 /* slots a column */
#define HELL_SLOT_H  2                  /* pixels a slot, down */
#define HELL_COL_W   2                  /* pixels a column, across */
#define HELL_COPY_H  (HELL_ROWS * HELL_SLOT_H)
#define HELL_GAP     2                  /* between text lines */
#define HELL_LINE_H  (2 * HELL_COPY_H + HELL_GAP)

struct hell_strip {
    uint8_t *px;                        /* w x h, row after row */
    int w, h, lines;                    /* h = lines * HELL_LINE_H */
    int x;                              /* the next column's left edge, in the bottom line */
};

/* the bytes a picture @w wide and @lines lines high needs */
#define HELL_STRIP_BYTES(w, lines) ((w) * (lines) * HELL_LINE_H)

/* @px (HELL_STRIP_BYTES) cleared */
void hell_strip_init(struct hell_strip *s, uint8_t *px, int w, int lines);
void hell_strip_clear(struct hell_strip *s);
/* one column (HELL_ROWS grey levels, top first) at the cursor, through
 * @contrast (hell_grey). Returns 1 when the lines moved up first (the
 * whole picture changed), else 0 (only the column's place: hell_strip_at). */
int hell_strip_put(struct hell_strip *s, const uint8_t *col, int contrast);
/* where the last column went: its left edge and top (both copies under it) */
void hell_strip_last(const struct hell_strip *s, int *x, int *y);

/* the contrast: 0 the levels as they are .. HELL_CONTRASTS-1 nearly black
 * and white */
#define HELL_CONTRASTS 4
uint8_t hell_grey(int level, int contrast);

/* the tone: Hz on a waterfall of @w pixels spanning 0..@span_hz and back,
 * kept in the receiver's range and on 10 Hz */
#define HELL_TONE_MIN  300              /* o705_hellt_rx_init's range */
#define HELL_TONE_MAX  2700             /* and the SSB filter's top, less the signal's width */
#define HELL_TONE_STEP 10
int hell_tone(int hz);                  /* in range, on a 10 Hz step */
int hell_tone_x(int hz, int w, int span_hz);
int hell_x_tone(int x, int w, int span_hz);
/* FSK Hell: the two tones @shift_bins apart around @bin (a touch, snapped
 * to a signal) in the spectrum @db (@bins bins, as dig_snap's): the lower
 * one's bin. The touched line is the lower if the line @shift_bins above it
 * is stronger than the one below, else the upper. */
int hell_pair_low(const int16_t *db, int bins, int bin, int shift_bins);

#endif
