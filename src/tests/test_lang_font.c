/* lang_font.c: the card's font file read into LVGL fonts, and attached as
 * the built-in fonts' fallback. A good file, fed in pieces of any size;
 * one cut short at every length; a wrong magic; one too big; bad glyph
 * entries; characters no font has; and a fuzz of spoilt files, each face
 * in memory of exactly its size (the address checks see a byte past it).
 * LVGL's own lookup (lv_font.c, lv_font_fmt_txt.c) finds the glyphs. */
#include <stdlib.h>
#include "host.h"
#include "lib.h"
#include "lang_font.h"
#include "theme.h"
#include "lang_font_host.h"

/* ------------------------------------------------------------ a file */

static uint8_t file[64 * 1024];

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

#define glyph_bytes lfont_glyph_bytes
#define spec        lfont_spec

/* a file with @faces faces, as tools/lang_font.py writes one: its size */
static uint32_t build(const struct spec *s, int faces)
{
    return lfont_build(file, s, faces);
}

static const struct spec two[] = {
    { 12, 3, { 0x41, 0x3042, 0x65E5 } },                /* A あ 日 */
    { 16, 3, { 0x3042, 0x65E5, 0x8A9E } },              /* あ 日 語 */
};

static struct lfont_file lf;
static void *mem[LFONT_FACES];
static char why[64];

/* 1 if @s holds @sub */
static int has(const char *s, const char *sub)
{
    for (; *s; s++) {
        int i = 0;

        while (sub[i] && s[i] == sub[i])
            i++;
        if (!sub[i])
            return 1;
    }
    return 0;
}

static void drop(void)
{
    lfont_detach();
    for (int i = 0; i < LFONT_FACES; i++) {
        free(mem[i]);
        mem[i] = 0;
    }
}

/* @data (@n bytes) read as lang_card.c reads the card: the header, memory
 * of each face's exact size, the file fed in pieces of @piece bytes, each
 * face made. 0, or -1 (why in why[]), the memory then given back */
static int load(const uint8_t *data, uint32_t n, uint32_t piece)
{
    drop();
    why[0] = 0;
    if (lfont_head(&lf, data, n < 512 ? n : 512, n, why, sizeof why))
        return -1;
    for (int i = 0; i < lf.faces; i++)
        mem[i] = malloc(lf.face[i].mem);
    if (!piece)
        piece = n;
    for (uint32_t pos = 0; pos < n; pos += piece)
        lfont_feed(&lf, mem, pos, data + pos, n - pos < piece ? n - pos : piece);
    for (int i = 0; i < lf.faces; i++)
        if (lfont_make(&lf.face[i], mem[i], why, sizeof why)) {
            drop();
            return -1;
        }
    return 0;
}

static const lv_font_t *face(int i)
{
    return mem[i];                      /* the lv_font_t at its start */
}

/* glyph @cp through @font and its fallback: the font that has it, or 0 */
static const lv_font_t *find(const lv_font_t *font, uint32_t cp, lv_font_glyph_dsc_t *g)
{
    lv_font_glyph_dsc_t mine;

    if (!g)
        g = &mine;
    return lv_font_get_glyph_dsc(font, g, cp, 0) ? g->resolved_font : 0;
}

/* the bitmap byte of glyph @cp in face @f: its first */
static int bitmap_byte(const lv_font_t *f, uint32_t cp)
{
    lv_font_glyph_dsc_t g;
    const lv_font_fmt_txt_dsc_t *d;

    if (find(f, cp, &g) != f)
        return -1;
    d = f->dsc;
    return d->glyph_bitmap[d->glyph_dsc[g.gid.index].bitmap_index];
}

/* ------------------------------------------------------------ tests */

static void good(void)
{
    uint32_t n = build(two, 2);
    static const uint32_t pieces[] = { 0, 1, 3, 7, 64, 512 };

    for (unsigned p = 0; p < sizeof pieces / sizeof pieces[0]; p++) {
        CHECK_EQ(load(file, n, pieces[p]), 0);
        CHECK_EQ(lf.faces, 2);
        CHECK_EQ(face(0)->line_height, 16);
        CHECK_EQ(bitmap_byte(face(0), 0x3042), 0x42);
        CHECK_EQ(bitmap_byte(face(0), 0x65E5), 0xE5);
        CHECK_EQ(bitmap_byte(face(0), 0x41), 0x41);
        CHECK_EQ(bitmap_byte(face(1), 0x8A9E), 0x9E);
        CHECK_EQ(bitmap_byte(face(1), 0x41), -1);        /* not in the 16 */
    }
    /* the memory a face takes: its part, the 8-byte glyph 0, the structs */
    CHECK_EQ(lf.face[0].mem, lf.face[0].len + 8 + (uint32_t)(sizeof(lv_font_t) +
             sizeof(lv_font_fmt_txt_dsc_t) + sizeof(lv_font_fmt_txt_cmap_t)));
    CHECK_EQ(lf.face[0].len, 3 * 8 + 8 + ((3 * glyph_bytes(12) + 3) & ~3u));   /* bitmap to 4 */
    {
        lv_font_glyph_dsc_t g;

        CHECK(find(face(1), 0x65E5, &g) == face(1));
        CHECK_EQ(g.box_w, 8);
        CHECK_EQ(g.box_h, 8);
        CHECK_EQ(g.ofs_y, -1);
        CHECK_EQ(g.adv_w, 9);
    }

    /* attached: each built-in font its face of the largest size not above
     * its own (else the smallest); Latin from the built-in font still */
    lfont_attach(mem, &lf);
    CHECK(ui_font_semi_10.fallback == face(0));         /* none <= 10: the smallest */
    CHECK(ui_font_semi_12.fallback == face(0));
    CHECK(ui_font_semi_14.fallback == face(0));
    CHECK(ui_font_bold_16.fallback == face(1));
    CHECK(ui_font_bold_18.fallback == face(1));
    CHECK(ui_font_bold_28.fallback == face(1));
    CHECK(find(&ui_font_semi_14, 'A', 0) == &ui_font_semi_14);
    CHECK(find(&ui_font_semi_14, 0x3042, 0) == face(0));
    CHECK(find(&ui_font_bold_18, 0x8A9E, 0) == face(1));
    /* missing glyphs: in no font, nothing found, nothing read */
    CHECK(find(&ui_font_semi_14, 0x8A9E, 0) == 0);      /* only in the 16 */
    CHECK(find(&ui_font_semi_14, 0x4E00, 0) == 0);
    CHECK(find(&ui_font_bold_16, 0x3041, 0) == 0);
    CHECK(find(&ui_font_bold_16, 0xFFFF, 0) == 0);
    CHECK(find(&ui_font_bold_16, 0x10000, 0) == 0);
    CHECK(find(&ui_font_semi_12, 0x1F, 0) == 0);
    lfont_detach();
    CHECK(ui_font_semi_14.fallback == 0);
    CHECK(find(&ui_font_semi_14, 0x3042, 0) == 0);

    /* one face: every built-in font gets it */
    n = build(&two[1], 1);
    CHECK_EQ(load(file, n, 5), 0);
    lfont_attach(mem, &lf);
    CHECK(ui_font_semi_10.fallback == face(0) && ui_font_bold_28.fallback == face(0));
    drop();
}

static void truncated(void)
{
    uint32_t n = build(two, 2);
    int refused = 0;

    /* cut at every length: the size it says is not the file's */
    for (uint32_t len = 0; len < n; len++)
        refused += load(file, len, 0) < 0;
    CHECK_EQ(refused, (int)n);
    CHECK(load(file, n - 1, 0) < 0 && has(why, "cut short"));
    /* cut, and its size made to match: shorter than its sizes say */
    refused = 0;
    for (uint32_t len = 16; len < n; len++) {
        put32(file + 8, len);
        refused += load(file, len, 0) < 0;
    }
    CHECK_EQ(refused, (int)(n - 16));
    /* longer than its sizes say */
    n = build(two, 2);
    put32(file + 8, n + 4);
    CHECK(load(file, n + 4, 0) < 0 && has(why, "longer"));
    /* the header itself short of the bytes given */
    n = build(two, 2);
    CHECK_EQ(lfont_head(&lf, file, 20, n, why, sizeof why), -1);
    CHECK(has(why, "header") != 0);
}

static void wrong_magic(void)
{
    uint32_t n = build(two, 2);

    file[0] = 'X';
    CHECK(load(file, n, 0) < 0 && has(why, "not a ShackBox font"));
    n = build(two, 2);
    file[7] = '2';                      /* a later version: not read */
    CHECK(load(file, n, 0) < 0);
    CHECK(load((const uint8_t *)"LANG_NAME=x\n", 12, 0) < 0);   /* a text file */
}

static void too_big(void)
{
    uint32_t n = build(two, 2);

    CHECK_EQ(lfont_head(&lf, file, n, LFONT_MAX + 1, why, sizeof why), -1);
    CHECK(has(why, "too big") != 0);
    /* faces: none, or more than LFONT_FACES */
    file[12] = 0;
    CHECK(load(file, n, 0) < 0);
    file[12] = LFONT_FACES + 1;
    CHECK(load(file, n, 0) < 0);
    /* a face's entry out of bounds, one at a time */
    {
        static const struct {
            int at, v;
        } spoil[] = {
            { 0, 5 }, { 0, 65 }, { 1, 3 }, { 1, 0 }, { 2, 0 }, { 3, 200 }, { 6, 1 }, { 12, 1 },
        };

        for (unsigned i = 0; i < sizeof spoil / sizeof spoil[0]; i++) {
            build(two, 2);
            file[16 + spoil[i].at] = (uint8_t)spoil[i].v;
            CHECK(load(file, n, 0) < 0);
        }
    }
    build(two, 2);
    put16(file + 16 + 4, LFONT_GLYPHS + 1);
    CHECK(load(file, n, 0) < 0);
    build(two, 2);
    put16(file + 16 + 4, 0);
    CHECK(load(file, n, 0) < 0);
    build(two, 2);
    put32(file + 16 + 8, 1u << 20);
    CHECK(load(file, n, 0) < 0);
    build(two, 2);
    put32(file + 16 + 8, 2);            /* not a multiple of 4 */
    CHECK(load(file, n, 0) < 0);
}

static void bad_glyphs(void)
{
    uint32_t n;
    uint8_t *g = file + LFONT_HEAD(2);          /* face 0's glyphs */
    uint8_t *cps = g + 3 * 8;

    /* the last glyph past the bitmap's end */
    n = build(two, 2);
    put32(g + 16, 3 * glyph_bytes(12) | (uint32_t)16 << 20);
    CHECK(load(file, n, 0) < 0 && has(why, "outside the bitmap"));
    /* a box too big for its size */
    n = build(two, 2);
    g[4] = 25;
    CHECK(load(file, n, 0) < 0 && has(why, "box"));
    n = build(two, 2);
    g[7] = (uint8_t)(int8_t)-100;
    CHECK(load(file, n, 0) < 0);
    /* characters out of order, again, or a control character */
    n = build(two, 2);
    put16(cps + 2, 0x41);
    CHECK(load(file, n, 0) < 0 && has(why, "order"));
    n = build(two, 2);
    put16(cps + 2, 0x30);
    CHECK(load(file, n, 0) < 0);
    n = build(two, 2);
    put16(cps, 0x0A);
    CHECK(load(file, n, 0) < 0);
}

/* spoilt files: refused, or fonts whose every lookup stays inside them */
static void fuzz(void)
{
    uint32_t n0 = build(two, 2), used = 0;
    static uint8_t keep[sizeof file];

    memcpy(keep, file, n0);
    srand(705);
    for (int round = 0; round < 3000; round++) {
        uint32_t n = n0;

        memcpy(file, keep, n0);
        for (int k = 1 + rand() % 4; k--;)
            file[rand() % n] ^= (uint8_t)(1 << rand() % 8);
        if (rand() % 8 == 0)
            n = (uint32_t)rand() % n;                    /* cut too */
        if (load(file, n, 1 + rand() % 40))
            continue;
        used++;
        lfont_attach(mem, &lf);
        for (int i = 0; i < 64; i++) {
            uint32_t cp = rand() % 4 ? 0x3000u + (uint32_t)rand() % 0x6000 : (uint32_t)rand() % 0x10000;
            lv_font_glyph_dsc_t g;
            const lv_font_t *f = find(&ui_font_semi_14, cp, &g);

            if (f && f != &ui_font_semi_14) {
                const lv_font_fmt_txt_dsc_t *d = f->dsc;
                const lv_font_fmt_txt_glyph_dsc_t *e = &d->glyph_dsc[g.gid.index];
                uint32_t sum = 0, bytes = (e->box_w * e->box_h * d->bpp + 7) / 8;

                for (uint32_t b = 0; b < bytes; b++)
                    sum += d->glyph_bitmap[e->bitmap_index + b];
                CHECK(sum < 0x80000000u);
            }
        }
        drop();
    }
    CHECK(used > 0);                    /* some spoilt files still fonts (a bitmap byte) */
    drop();
}

int main(void)
{
    good();
    truncated();
    wrong_magic();
    too_big();
    bad_glyphs();
    fuzz();
    return check_done("test_lang_font");
}
