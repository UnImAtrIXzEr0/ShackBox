/* For the font tests: see lang_font_host.h */
#include <stdlib.h>
#include "lib.h"
#include "lang_font.h"
#include "lang_font_host.h"
#include "theme.h"

/* the built-in text fonts, stood in for: printable ASCII only, as ui/fonts */
static bool ascii_dsc(const lv_font_t *f, lv_font_glyph_dsc_t *d, uint32_t c, uint32_t next)
{
    (void)f;
    (void)next;
    if (c < 0x20 || c > 0x7E)
        return false;
    memset(d, 0, sizeof *d);
    d->adv_w = 7;
    d->box_w = 6;
    d->box_h = 9;
    d->format = LV_FONT_GLYPH_FORMAT_A4;
    return true;
}
#define UI_FONT(name, px) lv_font_t name = { .get_glyph_dsc = ascii_dsc, .line_height = (px) + (px) / 3 }
UI_FONT(ui_font_semi_10, 10);
UI_FONT(ui_font_semi_12, 12);
UI_FONT(ui_font_semi_14, 14);
UI_FONT(ui_font_bold_16, 16);
UI_FONT(ui_font_bold_18, 18);
UI_FONT(ui_font_bold_28, 28);

/* what LVGL's font files ask for besides, not used by a lookup: LVGL's
 * assert (lv_conf.h), its default font, lv_utils.c's file writer */
void rtos_recover(const char *why)
{
    (void)why;
    abort();
}
const lv_font_t lv_font_montserrat_14;
uint32_t lv_draw_buf_width_to_stride(uint32_t w, lv_color_format_t cf)
{
    (void)cf;
    return w;
}
lv_fs_res_t lv_fs_open(lv_fs_file_t *f, const char *path, lv_fs_mode_t mode)
{
    return LV_FS_RES_NOT_IMP;
}
lv_fs_res_t lv_fs_write(lv_fs_file_t *f, const void *buf, uint32_t n, uint32_t *bw)
{
    return LV_FS_RES_NOT_IMP;
}
lv_fs_res_t lv_fs_close(lv_fs_file_t *f)
{
    return LV_FS_RES_NOT_IMP;
}
void lv_image_cache_drop(const void *src)
{
}

/* ------------------------------------------------------------ a file */

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    put16(p, v);
    put16(p + 2, v >> 16);
}

uint32_t lfont_box(uint8_t px)
{
    return px / 2u;
}

uint32_t lfont_glyph_bytes(uint8_t px)
{
    return (lfont_box(px) * lfont_box(px) * 4 + 7) / 8;
}

uint32_t lfont_build(uint8_t *out, const struct lfont_spec *s, int faces)
{
    uint32_t at = LFONT_HEAD(faces);

    memset(out, 0, 64 * 1024);
    memcpy(out, LFONT_MAGIC, 8);
    out[12] = (uint8_t)faces;
    for (int f = 0; f < faces; f++) {
        uint8_t *e = out + 16 + 16 * f, *g = out + at;
        uint32_t bitmap = 0, cps, b = 0;

        for (int i = 0; i < s[f].n; i++) {
            put32(g + 8 * i, bitmap | (uint32_t)(16 * (lfont_box(s[f].px) + 1)) << 20);
            g[8 * i + 4] = g[8 * i + 5] = (uint8_t)lfont_box(s[f].px);
            g[8 * i + 6] = 0;
            g[8 * i + 7] = (uint8_t)(int8_t)-1;
            bitmap += lfont_glyph_bytes(s[f].px);
        }
        bitmap = (bitmap + 3) & ~3u;
        cps = (s[f].n * 2u + 3) & ~3u;
        for (int i = 0; i < s[f].n; i++)
            put16(g + 8 * s[f].n + 2 * i, s[f].cp[i]);
        for (int i = 0; i < s[f].n; i++)
            for (uint32_t k = 0; k < lfont_glyph_bytes(s[f].px); k++)
                g[8 * s[f].n + cps + b++] = (uint8_t)s[f].cp[i];
        e[0] = s[f].px;
        e[1] = 4;
        e[2] = (uint8_t)(s[f].px + s[f].px / 3);
        e[3] = (uint8_t)(s[f].px / 4);
        put16(e + 4, (uint32_t)s[f].n);
        put32(e + 8, bitmap);
        at += 8u * s[f].n + cps + bitmap;
    }
    put32(out + 8, at);
    return at;
}
