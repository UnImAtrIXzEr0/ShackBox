/* RECORD's files and buffer: see recfile.h */
#include "lib.h"
#include "recfile.h"

static void wav_put16(uint8_t *p, uint32_t x)
{
    p[0] = (uint8_t)x;
    p[1] = (uint8_t)(x >> 8);
}

static void wav_put32(uint8_t *p, uint32_t x)
{
    wav_put16(p, x);
    wav_put16(p + 2, x >> 16);
}

static uint32_t wav_get16(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8;
}

static uint32_t wav_get32(const uint8_t *p)
{
    return wav_get16(p) | wav_get16(p + 2) << 16;
}

void rec_wav_header(uint8_t *h, uint32_t rate, uint32_t data_bytes)
{
    memcpy(h, "RIFF", 4);
    wav_put32(h + 4, 36 + data_bytes);
    memcpy(h + 8, "WAVEfmt ", 8);
    wav_put32(h + 16, 16);              /* the fmt chunk's size */
    wav_put16(h + 20, 1);               /* PCM */
    wav_put16(h + 22, 1);               /* mono */
    wav_put32(h + 24, rate);
    wav_put32(h + 28, rate * 2);        /* bytes a second */
    wav_put16(h + 32, 2);               /* bytes a frame */
    wav_put16(h + 34, 16);              /* bits a sample */
    memcpy(h + 36, "data", 4);
    wav_put32(h + 40, data_bytes);
}

int rec_wav_check(const uint8_t *h, int n, uint32_t *rate, uint32_t *data_bytes)
{
    if (n < REC_HEADER || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVEfmt ", 8) ||
        wav_get32(h + 16) != 16 || wav_get16(h + 20) != 1 || wav_get16(h + 22) != 1 ||
        wav_get16(h + 34) != 16 || memcmp(h + 36, "data", 4) || !wav_get32(h + 24))
        return -1;
    *rate = wav_get32(h + 24);
    *data_bytes = wav_get32(h + 40);
    return 0;
}

int rec_number(const char *name)
{
    static const char ext[] = ".WAV";
    int n = 0;

    for (int i = 0; i < 3; i++)
        if ((name[i] & ~0x20) != "REC"[i])
            return -1;
    for (int i = 3; i < 8; i++) {
        if (name[i] < '0' || name[i] > '9')
            return -1;
        n = n * 10 + name[i] - '0';
    }
    for (int i = 0; i < 4; i++)
        if ((name[8 + i] == '.' ? '.' : name[8 + i] & ~0x20) != ext[i])
            return -1;
    return name[12] || !n ? -1 : n;
}

void rec_name(char *out, int n)
{
    format(out, 13, "REC%05d.WAV", n < 0 ? 0 : n > REC_MAX_NO ? REC_MAX_NO : n);
}

uint32_t rec_seconds(uint32_t data_bytes, uint32_t rate)
{
    return rate ? data_bytes / 2 / rate : 0;
}

void rec_time(char *t, int size, uint32_t s)
{
    if (s >= 3600)
        format(t, size, "%lu:%02lu:%02lu", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60),
               (unsigned long)(s % 60));
    else
        format(t, size, "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
}

uint16_t rec_fat_date(int year, int month, int day)
{
    return (uint16_t)((year - 1980) << 9 | month << 5 | day);
}

uint16_t rec_fat_time(int hh, int mm, int ss)
{
    return (uint16_t)(hh << 11 | mm << 5 | ss / 2);
}

void rec_ring_put(struct rec_ring *r, int16_t s)
{
    uint32_t w = r->wr;

    r->buf[w & (r->n - 1)] = s;
    __asm__ volatile("" ::: "memory");  /* the sample in place before the count */
    r->wr = w + 1;
}

void rec_ring_skip(struct rec_ring *r)
{
    r->rd = r->wr;
}

uint32_t rec_ring_count(struct rec_ring *r)
{
    uint32_t w = r->wr;

    if (w - r->rd > r->n) {             /* overrun: the oldest are gone */
        r->lost += w - r->rd - r->n;
        r->rd = w - r->n;
    }
    return w - r->rd;
}

uint32_t rec_ring_take(struct rec_ring *r, int16_t *out, uint32_t max)
{
    uint32_t n = rec_ring_count(r);

    if (n > max)
        n = max;
    for (uint32_t i = 0; i < n; i++)
        out[i] = r->buf[(r->rd + i) & (r->n - 1)];
    r->rd += n;
    return n;
}
