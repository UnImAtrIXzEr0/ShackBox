/* The screen simulator's screenshots: the RGB565 frame buffer as a PNG,
 * 8-bit RGB, with no library: the image data in stored (uncompressed)
 * deflate blocks, about 390 kB for 480 x 272. */
#include <stdio.h>
#include <stdlib.h>
#include "sim.h"

static uint32_t crc_table[256];

static uint32_t crc(uint32_t c, const uint8_t *p, size_t n)
{
    if (!crc_table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;

            for (int k = 0; k < 8; k++)
                v = v & 1 ? 0xEDB88320u ^ v >> 1 : v >> 1;
            crc_table[i] = v;
        }
    c = ~c;
    while (n--)
        c = crc_table[(c ^ *p++) & 0xFF] ^ c >> 8;
    return ~c;
}

static void be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v;
}

static int chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n)
{
    uint8_t h[8];
    uint32_t c;

    be32(h, n);
    for (int i = 0; i < 4; i++)
        h[4 + i] = (uint8_t)type[i];
    c = crc(crc(0, h + 4, 4), data, n);
    be32(h, n);
    if (fwrite(h, 1, 8, f) != 8 || (n && fwrite(data, 1, n, f) != n))
        return -1;
    be32(h, c);
    return fwrite(h, 1, 4, f) == 4 ? 0 : -1;
}

int sim_png_write(const char *file, const uint16_t *fb, int w, int h)
{
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    size_t raw_n = (size_t)h * (1 + (size_t)w * 3), blocks = (raw_n + 65534) / 65535;
    size_t z_n = 2 + raw_n + blocks * 5 + 4;
    uint8_t ihdr[13], *raw = malloc(raw_n), *z = malloc(z_n), *p;
    uint32_t a = 1, b = 0;
    FILE *f;
    int r = -1;

    if (!raw || !z)
        goto out;
    p = raw;
    for (int y = 0; y < h; y++) {
        *p++ = 0;                       /* no filter */
        for (int x = 0; x < w; x++) {
            uint16_t v = fb[y * w + x];
            uint8_t r5 = v >> 11, g6 = v >> 5 & 63, b5 = v & 31;

            *p++ = (uint8_t)(r5 << 3 | r5 >> 2);
            *p++ = (uint8_t)(g6 << 2 | g6 >> 4);
            *p++ = (uint8_t)(b5 << 3 | b5 >> 2);
        }
    }
    p = z;
    *p++ = 0x78, *p++ = 0x01;           /* zlib: deflate, 32 kB window */
    for (size_t at = 0; at < raw_n; ) {
        size_t n = raw_n - at > 65535 ? 65535 : raw_n - at;

        *p++ = at + n == raw_n;         /* BFINAL, stored */
        *p++ = (uint8_t)n, *p++ = (uint8_t)(n >> 8);
        *p++ = (uint8_t)~n, *p++ = (uint8_t)(~n >> 8);
        for (size_t i = 0; i < n; i++) {
            *p++ = raw[at + i];
            a = (a + raw[at + i]) % 65521;
            b = (b + a) % 65521;
        }
        at += n;
    }
    be32(p, b << 16 | a);
    p += 4;
    be32(ihdr, (uint32_t)w);
    be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8, ihdr[9] = 2, ihdr[10] = ihdr[11] = ihdr[12] = 0;   /* 8-bit RGB */
    if (!(f = fopen(file, "wb")))
        goto out;
    r = fwrite(sig, 1, 8, f) == 8 && !chunk(f, "IHDR", ihdr, 13) &&
        !chunk(f, "IDAT", z, (uint32_t)(p - z)) && !chunk(f, "IEND", 0, 0) ? 0 : -1;
    if (fclose(f))
        r = -1;
out:
    free(raw);
    free(z);
    return r;
}
