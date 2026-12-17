/* For the tests of ui/lang_font.c and of the card's font (test_lang_font,
 * test_lang_card): the built-in text fonts stood in for, what LVGL's font
 * files ask for besides the lookup, and a font file made as
 * tools/lang_font.py makes one (lang_font_host.c). */
#ifndef LANG_FONT_HOST_H
#define LANG_FONT_HOST_H

#include <stdint.h>

/* a face: its size and its characters, each glyph a square box of px/2
 * whose bitmap bytes are all (code point & 0xFF), 4 bits a pixel */
struct lfont_spec {
    uint8_t px;
    int n;
    uint16_t cp[8];
};

uint32_t lfont_box(uint8_t px);                 /* a glyph's box side */
uint32_t lfont_glyph_bytes(uint8_t px);         /* its bitmap's bytes */
/* a file of @faces faces into @out (64 KB at most): its size */
uint32_t lfont_build(uint8_t *out, const struct lfont_spec *s, int faces);

#endif
