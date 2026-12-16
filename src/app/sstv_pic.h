/* SSTV's pure parts (sstv_pic.c), without the card, the radio or LVGL, so
 * the host tests run them (tests/test_sstv_pic.c): the 16 to 12 kHz
 * resampler, the picture's lines in RGB565, the BMP file written and read
 * back (scaled to the picture's size), the files' names, the audio level.
 * Integers only.
 *
 * The picture: Martin M1/M2's 320 x 256, RGB565, kept in memory as the
 * very bytes of its BMP file (SSTV_BMP_BYTES), so SAVE writes it as it is:
 *
 *   offset  size  what
 *   0       14    BITMAPFILEHEADER: "BM", the file's size (163908), 0, 0,
 *                 the pixels' offset (68)
 *   14      40    BITMAPINFOHEADER: 40, width 320, height -256 (negative:
 *                 the rows top first), 1 plane, 16 bits, BI_BITFIELDS (3),
 *                 the pixels' size (163840), 2835 x 2835 pixels a metre
 *                 (72 dpi), 0 colours, 0 important
 *   54      12    the masks: red 0xF800, green 0x07E0, blue 0x001F (RGB565)
 *   66      2     zero (the pixels 4-byte aligned)
 *   68      163840  the pixels: 256 rows of 320, each a 16-bit little-endian
 *                 RGB565 word, the top row first, 640 bytes a row (no padding)
 *
 * A 16-bit BI_BITFIELDS BMP opens in Windows, browsers, GIMP and Python's
 * PIL. Files are \IC-705\SSTV\SSTVnnnn.BMP, nnnn 0001..9999, the next after
 * the highest there.
 *
 * The viewer reads back any uncompressed BMP of 24 bits, or 16 bits
 * (5-5-5, or BI_BITFIELDS 5-6-5 / 5-5-5), top-first or bottom-first, up
 * to SSTV_RD_W_MAX wide, fed a piece at a time (as the card's sectors
 * come) and placed into the 320 x 256 picture by the nearest pixel; or
 * into a picture of another size (sstv_rd_init_to: the start screen's
 * 480 x 272, app/splash.c). */
#ifndef SSTV_PIC_H
#define SSTV_PIC_H

#include <stdint.h>

#define SSTV_W         320
#define SSTV_H         256
#define SSTV_BMP_OFF   68               /* the pixels in the file (and in memory) */
#define SSTV_BMP_BYTES (SSTV_BMP_OFF + SSTV_W * SSTV_H * 2)    /* 163908 */
#define SSTV_DIR       "SSTV"
#define SSTV_MAX_NO    9999

/* ------------------------------------------------------------ 16 to 12 kHz */

/* 3 up, 4 down: a 48-tap low-pass at 48 kHz (Blackman-windowed, -6 dB at
 * 5.6 kHz, flat to 3.5 kHz, 80 dB down on the images at 13.7..18 kHz),
 * as 3 phases of 16 taps, Q15, each phase summing to 1 */
#define SSTV_RS_TAPS 16

struct sstv_rs {
    int16_t x[2 * SSTV_RS_TAPS];        /* each sample twice: the window in one piece */
    int i;                              /* where the next goes */
    int acc;                            /* the next output's place, in 48 kHz steps past the newest input */
};

void sstv_rs_reset(struct sstv_rs *r);
/* one 16 kHz sample in; 1 with a 12 kHz sample in *@out (3 of every 4 calls) */
int sstv_rs_put(struct sstv_rs *r, int16_t s, int16_t *out);

/* ------------------------------------------------------------ pixels */

static inline uint16_t sstv_565(int r, int g, int b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xFF) >> 3));
}

/* @n pixels of R, G, B bytes (the decoder's line) to RGB565 */
void sstv_line_565(const uint8_t *rgb, uint16_t *out, int n);
/* the picture's row @y (0 the top) in a buffer laid out as the BMP file */
static inline uint16_t *sstv_row(uint8_t *file, int y)
{
    return (uint16_t *)(void *)(file + SSTV_BMP_OFF + (uint32_t)y * SSTV_W * 2);
}

/* ------------------------------------------------------------ the BMP file */

/* the header above, SSTV_BMP_OFF bytes, into @out */
void sstv_bmp_header(uint8_t *out);
/* the header and an all-black picture: a fresh buffer of SSTV_BMP_BYTES */
void sstv_bmp_blank(uint8_t *file);

/* the source rows @sy of @src_h shown on: the first in *@d0, the count
 * returned (0 if none: a picture taller than the destination skips rows).
 * Destination row d shows source row d * src_h / dst_h. */
int sstv_rows(int sy, int src_h, int dst_h, int *d0);

/* a picture @w x @h shown whole in a box @box_w x @box_h, its shape kept:
 * the scale (256 = 1:1, as LVGL's lv_image_set_scale) and the size it is
 * drawn at, every source column and row inside the box. The SSTV page
 * shows its 320 x 256 picture at 240 x 192 by it (scale 192). */
struct sstv_fit {
    int scale, w, h;
};

void sstv_fit_box(int w, int h, int box_w, int box_h, struct sstv_fit *out);

/* a BMP file read back a piece at a time */
#define SSTV_RD_W_MAX 1024
#define SSTV_RD_H_MAX 4096
#define SSTV_RD_HEAD  66                /* the bytes the header needs: up to the masks' end */
#define SSTV_RD_DST_W_MAX 480           /* the widest picture read into (the screen) */

enum { SSTV_RD_MORE = 0, SSTV_RD_DONE = 1, SSTV_RD_BAD = -1 };

struct sstv_rd {
    uint32_t at;                        /* the file's bytes taken */
    uint8_t head[SSTV_RD_HEAD];
    int ready;                          /* the header read and taken */
    int w, h, bpp, top_first;
    int g6;                             /* 16 bits: green 6 bits (5-6-5), else 5-5-5 */
    uint32_t off, stride;
    int row;                            /* the file's rows done */
    uint32_t fill;                      /* bytes in line[] */
    int dst_w, dst_h;                   /* the picture read into: its size, */
    uint32_t dst_off;                   /* ... and its first row's byte in the buffer */
    uint8_t line[SSTV_RD_W_MAX * 3];
};

/* to read a file into SSTV's picture, laid out as SSTV_BMP_BYTES */
void sstv_rd_init(struct sstv_rd *r);
/* to read one into a picture @w x @h (w at most SSTV_RD_DST_W_MAX) of
 * RGB565 rows, top first, @w * 2 bytes each, from byte @off of the buffer
 * given to sstv_rd_feed */
void sstv_rd_init_to(struct sstv_rd *r, int w, int h, uint32_t off);
/* the file's size, once its header is read: 1 it is @w x @h, 0 another;
 * -1 the header not read yet, or refused */
int sstv_rd_size_is(const struct sstv_rd *r, int w, int h);
/* @n bytes of the file, in order; its rows into @file (a buffer laid out
 * as SSTV_BMP_BYTES, or as sstv_rd_init_to said; the pixels only touched). SSTV_RD_MORE, SSTV_RD_DONE
 * when the last row is in (later bytes ignored), SSTV_RD_BAD a file not
 * taken (and every call after). */
int sstv_rd_feed(struct sstv_rd *r, const uint8_t *p, uint32_t n, uint8_t *file);

/* ------------------------------------------------------------ names */

/* "SSTVnnnn.BMP" for @n into @out (13 bytes) */
void sstv_name(char *out, int n);
/* @name's number if it is "SSTVnnnn.BMP" (any case), else -1 */
int sstv_number(const char *name);

/* ------------------------------------------------------------ level */

/* 10 log10(@ms / 32768^2) in tenths of a dB (0 full scale, down to -990):
 * @ms a mean of squared samples */
int sstv_db10(uint32_t ms);

#endif
