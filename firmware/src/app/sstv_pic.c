/* SSTV's pure parts: see sstv_pic.h */
#include <string.h>
#include "sstv_pic.h"

/* ------------------------------------------------------------ 16 to 12 kHz */

/* phase p, tap i: h[p + 3 i] of the 48-tap filter at 48 kHz (sstv_pic.h) */
static const int16_t rs_h[3][SSTV_RS_TAPS] = {
    { 0, 15, 32, -365, 814, -112, -3532, 11548, 22390, 4449, -3507, 1041, 189, -258, 65, -1 },
    { -2, 45, -86, -245, 1259, -1933, -937, 18283, 18283, -937, -1933, 1259, -245, -86, 45, -2 },
    { -1, 65, -258, 189, 1041, -3507, 4449, 22390, 11548, -3532, -112, 814, -365, 32, 15, 0 },
};

void sstv_rs_reset(struct sstv_rs *r)
{
    memset(r, 0, sizeof *r);
}

/* Upsampled by 3, the 48 kHz stream's sample t = 3 k + p (k an input,
 * p 0..2) is sum_i h[p + 3 i] x[k - i]; every 4th of them is an output.
 * acc: the next output's t less 3 times the newest input's k. */
int sstv_rs_put(struct sstv_rs *r, int16_t s, int16_t *out)
{
    int got = 0;

    r->i = r->i ? r->i - 1 : SSTV_RS_TAPS - 1;
    r->x[r->i] = r->x[r->i + SSTV_RS_TAPS] = s;     /* x[i] the newest, x[i + 1] the one before */
    if (r->acc < 3) {
        const int16_t *h = rs_h[r->acc], *x = &r->x[r->i];
        int32_t a = 1 << 14;

        for (int k = 0; k < SSTV_RS_TAPS; k++)
            a += (int32_t)h[k] * x[k];
        a >>= 15;
        *out = (int16_t)(a > 32767 ? 32767 : a < -32768 ? -32768 : a);
        got = 1;
        r->acc += 4;
    }
    r->acc -= 3;
    return got;
}

/* ------------------------------------------------------------ pixels */

void sstv_line_565(const uint8_t *rgb, uint16_t *out, int n)
{
    for (int i = 0; i < n; i++, rgb += 3)
        out[i] = sstv_565(rgb[0], rgb[1], rgb[2]);
}

/* ------------------------------------------------------------ the BMP file */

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

static uint32_t get16(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

static uint32_t get32(const uint8_t *p)
{
    return get16(p) | get16(p + 2) << 16;
}

void sstv_bmp_header(uint8_t *out)
{
    memset(out, 0, SSTV_BMP_OFF);
    out[0] = 'B';
    out[1] = 'M';
    put32(out + 2, SSTV_BMP_BYTES);
    put32(out + 10, SSTV_BMP_OFF);
    put32(out + 14, 40);
    put32(out + 18, SSTV_W);
    put32(out + 22, (uint32_t)-SSTV_H);     /* top row first */
    put16(out + 26, 1);
    put16(out + 28, 16);
    put32(out + 30, 3);                     /* BI_BITFIELDS */
    put32(out + 34, SSTV_W * SSTV_H * 2);
    put32(out + 38, 2835);
    put32(out + 42, 2835);
    put32(out + 54, 0xF800);
    put32(out + 58, 0x07E0);
    put32(out + 62, 0x001F);
}

void sstv_bmp_blank(uint8_t *file)
{
    sstv_bmp_header(file);
    memset(file + SSTV_BMP_OFF, 0, SSTV_BMP_BYTES - SSTV_BMP_OFF);
}

void sstv_fit_box(int w, int h, int box_w, int box_h, struct sstv_fit *out)
{
    int sx = box_w * 256 / w, sy = box_h * 256 / h;

    out->scale = sx < sy ? sx : sy;
    out->w = w * out->scale / 256;
    out->h = h * out->scale / 256;
}

int sstv_rows(int sy, int src_h, int dst_h, int *d0)
{
    /* d shows sy when sy * dst_h <= d * src_h < (sy + 1) * dst_h */
    int a = (sy * dst_h + src_h - 1) / src_h, b = ((sy + 1) * dst_h + src_h - 1) / src_h;

    if (a > dst_h)
        a = dst_h;
    if (b > dst_h)
        b = dst_h;
    *d0 = a;
    return b - a;
}

void sstv_rd_init(struct sstv_rd *r)
{
    sstv_rd_init_to(r, SSTV_W, SSTV_H, SSTV_BMP_OFF);
}

void sstv_rd_init_to(struct sstv_rd *r, int w, int h, uint32_t off)
{
    r->at = 0;
    r->ready = 0;
    r->row = 0;
    r->fill = 0;
    r->dst_w = w < 1 ? 1 : w > SSTV_RD_DST_W_MAX ? SSTV_RD_DST_W_MAX : w;
    r->dst_h = h < 1 ? 1 : h;
    r->dst_off = off;
}

int sstv_rd_size_is(const struct sstv_rd *r, int w, int h)
{
    if (r->ready <= 0)
        return -1;
    return r->w == w && r->h == h;
}

/* the header taken, or not: 0 or -1 */
static int take_head(struct sstv_rd *r)
{
    const uint8_t *h = r->head;
    uint32_t hs = get32(h + 14), comp = get32(h + 30);
    int32_t w = (int32_t)get32(h + 18), ht = (int32_t)get32(h + 22);

    if (h[0] != 'B' || h[1] != 'M' || hs < 40 || get16(h + 26) != 1)
        return -1;
    r->bpp = (int)get16(h + 28);
    r->off = get32(h + 10);
    r->top_first = ht < 0;
    if (ht < 0)
        ht = -ht;
    if (w < 1 || w > SSTV_RD_W_MAX || ht < 1 || ht > SSTV_RD_H_MAX || r->off < 14 + 40)
        return -1;
    r->w = (int)w;
    r->h = (int)ht;
    r->g6 = 0;
    if (r->bpp == 24 && comp == 0) {
        ;
    } else if (r->bpp == 16 && comp == 0) {
        ;                               /* 5-5-5 */
    } else if (r->bpp == 16 && comp == 3) {
        uint32_t rm = get32(h + 54), gm = get32(h + 58), bm = get32(h + 62);

        if (r->off < SSTV_RD_HEAD)
            return -1;
        if (rm == 0xF800 && gm == 0x07E0 && bm == 0x001F)
            r->g6 = 1;
        else if (!(rm == 0x7C00 && gm == 0x03E0 && bm == 0x001F))
            return -1;
    } else {
        return -1;                      /* palettes, 32 bits, compressed: not here */
    }
    r->stride = ((uint32_t)r->w * (uint32_t)r->bpp / 8 + 3) & ~3u;
    return 0;
}

/* the file's row r->row, complete in line[], into the picture */
static void place(struct sstv_rd *r, uint8_t *file)
{
    int sy = r->top_first ? r->row : r->h - 1 - r->row, d0, n = sstv_rows(sy, r->h, r->dst_h, &d0);
    uint16_t px[SSTV_RD_DST_W_MAX];

    if (!n)
        return;
    for (int x = 0; x < r->dst_w; x++) {
        uint32_t sx = (uint32_t)x * (uint32_t)r->w / (uint32_t)r->dst_w;
        const uint8_t *p;

        if (r->bpp == 24) {
            p = r->line + sx * 3;
            px[x] = sstv_565(p[2], p[1], p[0]);         /* B, G, R in the file */
        } else {
            uint32_t v = get16(r->line + sx * 2);

            px[x] = r->g6 ? (uint16_t)v
                          : (uint16_t)((v & 0x7C00) << 1 | (v & 0x03E0) << 1 | (v & 0x0200) >> 4 | (v & 0x001F));
        }
    }
    for (int i = 0; i < n; i++)
        memcpy(file + r->dst_off + (uint32_t)(d0 + i) * (uint32_t)r->dst_w * 2, px, (uint32_t)r->dst_w * 2);
}

/* @n bytes from the file's byte r->at on, once the header is taken */
static void body(struct sstv_rd *r, const uint8_t *p, uint32_t n, uint8_t *file)
{
    while (n && r->row < r->h) {
        uint32_t k, use;

        if (r->at < r->off) {           /* anything between the header and the pixels */
            k = r->off - r->at < n ? r->off - r->at : n;
            r->at += k;
            p += k;
            n -= k;
            continue;
        }
        k = r->stride - r->fill < n ? r->stride - r->fill : n;
        use = r->fill >= sizeof r->line ? 0 : sizeof r->line - r->fill < k ? sizeof r->line - r->fill : k;
        memcpy(r->line + r->fill, p, use);      /* any padding past line[] dropped */
        r->fill += k;
        r->at += k;
        p += k;
        n -= k;
        if (r->fill == r->stride) {
            place(r, file);
            r->fill = 0;
            r->row++;
        }
    }
}

int sstv_rd_feed(struct sstv_rd *r, const uint8_t *p, uint32_t n, uint8_t *file)
{
    if (r->ready < 0)
        return SSTV_RD_BAD;
    while (n && !r->ready) {            /* the header */
        r->head[r->at++] = *p++;
        n--;
        if (r->at == SSTV_RD_HEAD) {
            if (take_head(r)) {
                r->ready = -1;
                return SSTV_RD_BAD;
            }
            r->ready = 1;
            if (r->off < SSTV_RD_HEAD) {        /* the pixels began inside it (a 24-bit file: at 54) */
                r->at = r->off;
                body(r, r->head + r->off, SSTV_RD_HEAD - r->off, file);
            }
        }
    }
    if (r->ready)
        body(r, p, n, file);
    return r->ready > 0 && r->row >= r->h ? SSTV_RD_DONE : SSTV_RD_MORE;
}

/* ------------------------------------------------------------ names */

void sstv_name(char *out, int n)
{
    static const char pre[] = "SSTV", ext[] = ".BMP";

    memcpy(out, pre, 4);
    for (int i = 7; i >= 4; i--, n /= 10)
        out[i] = (char)('0' + n % 10);
    memcpy(out + 8, ext, 5);
}

static int upper(int c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

int sstv_number(const char *name)
{
    static const char want[] = "SSTV####.BMP";
    int n = 0;

    for (int i = 0; i < 12; i++) {
        int c = upper((unsigned char)name[i]);

        if (want[i] == '#') {
            if (c < '0' || c > '9')
                return -1;
            n = n * 10 + c - '0';
        } else if (c != want[i]) {
            return -1;
        }
    }
    return name[12] ? -1 : n;
}

/* ------------------------------------------------------------ level */

/* 1000 log2(1 + k / 16), k 0..16 */
static const uint16_t log2_frac[17] = {
    0, 87, 170, 248, 322, 392, 459, 524, 585, 644, 700, 755, 807, 858, 907, 954, 1000,
};

int sstv_db10(uint32_t ms)
{
    int msb = 31, k, rem, l2;           /* 1000 log2(ms) */
    int32_t db10;

    if (!ms)
        return -990;
    while (!(ms >> msb))
        msb--;
    /* the bits under the top one: 4 for the table, the rest between its steps */
    if (msb >= 12) {
        k = (int)(ms >> (msb - 4)) & 15;
        rem = (int)(ms >> (msb - 12)) & 255;
    } else {
        k = (int)((ms << 4) >> msb) & 15;
        rem = (int)((ms << 12) >> msb) & 255;
    }
    l2 = msb * 1000 + log2_frac[k] + (log2_frac[k + 1] - log2_frac[k]) * rem / 256;
    /* 10 log10(x) = 3.0103 log2(x); full scale 2^30 */
    db10 = (int32_t)(l2 - 30000) * 30103 / 1000000;
    return db10 < -990 ? -990 : db10 > 0 ? 0 : (int)db10;
}
