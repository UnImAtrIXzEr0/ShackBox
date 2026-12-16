/* APRS receive's arithmetic: see aprs_view.h */
#include <string.h>
#include "aprs_view.h"

/* the low-pass's three phases (h[p + 3 m], m = 0..15), each summing to
 * 32768: tools-free, made once from the windowed sinc (fc 6.5 kHz at
 * 48 kHz, Blackman, 48 taps): 0 dB to 3 kHz, -25 dB at 8 kHz, -85 dB
 * from 10 kHz */
static const int16_t up_h[3][APRS_UP_TAPS] = {
    { 0, -23, 91, -89, -342, 1732, -4542, 10151, 25778, 1331, -2400, 1611, -683, 161, -3, -5 },
    { 1, -35, 188, -476, 601, 268, -3798, 19635, 19635, -3798, 268, 601, -476, 188, -35, 1 },
    { -5, -3, 161, -683, 1611, -2400, 1331, 25778, 10151, -4542, 1732, -342, -89, 91, -23, 0 },
};

void aprs_up_init(struct aprs_up *u)
{
    memset(u, 0, sizeof *u);
}

static int16_t up_one(const struct aprs_up *u, int p)
{
    int32_t s = 1 << 14;                /* rounded */

    for (int m = 0; m < APRS_UP_TAPS; m++)
        s += (int32_t)up_h[p][m] * u->h[m];
    s >>= 15;
    return (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
}

/* input i is 48 kHz sample 3 i; the outputs are the even 48 kHz samples
 * 3 i + p (p 0..2): p 0 and 2 after an even input, p 1 after an odd */
int aprs_up_run(struct aprs_up *u, const int16_t *in, int n, int16_t *out)
{
    int k = 0;

    for (int i = 0; i < n; i++) {
        memmove(u->h + 1, u->h, (APRS_UP_TAPS - 1) * sizeof u->h[0]);
        u->h[0] = in[i];
        if (u->odd) {
            out[k++] = up_one(u, 1);
        } else {
            out[k++] = up_one(u, 0);
            out[k++] = up_one(u, 2);
        }
        u->odd ^= 1;
    }
    return k;
}

int aprs_tnc2_split(const char *t, int len, char src[APRS_CALL], char path[APRS_PATH])
{
    int i = 0, s = 0, p = 0;

    while (i < len && t[i] != '>' && t[i] != ':') {
        if (s == APRS_CALL - 1)
            return -1;                  /* too long for a call */
        src[s++] = t[i++];
    }
    src[s] = 0;
    if (!s || i == len || t[i] != '>')
        return -1;
    while (i < len && t[i] != ',' && t[i] != ':')
        i++;                            /* the destination */
    if (i == len)
        return -1;
    if (t[i] == ',')
        i++;
    while (i < len && t[i] != ':') {
        if (p < APRS_PATH - 1)
            path[p++] = t[i];
        i++;
    }
    path[p] = 0;
    return i < len ? 0 : -1;
}

static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

static void copy(char *to, const char *from, int cap)
{
    int i = 0;

    while (i < cap - 1 && from[i]) {
        to[i] = from[i];
        i++;
    }
    to[i] = 0;
}

void aprs_paths_put(struct aprs_paths *p, const char *call, const char *path, uint32_t at)
{
    struct aprs_heard *e = 0, *old = &p->e[0];

    for (int i = 0; i < APRS_PATHS && !e; i++) {
        if (p->e[i].used && same(p->e[i].call, call))
            e = &p->e[i];
        else if (p->e[i].used < old->used)
            old = &p->e[i];             /* the free one, or heard longest ago */
    }
    if (!e)
        e = old;
    copy(e->call, call, APRS_CALL);
    copy(e->path, path, APRS_PATH);
    e->at = at;
    if (!++p->n)
        p->n = 1;
    e->used = p->n;
}

const struct aprs_heard *aprs_paths_get(const struct aprs_paths *p, const char *call)
{
    for (int i = 0; i < APRS_PATHS; i++)
        if (p->e[i].used && same(p->e[i].call, call))
            return &p->e[i];
    return 0;
}

static void put_num(char *out, int cap, uint32_t v, char unit)
{
    char d[12];
    int n = 0, k = 0;

    do
        d[n++] = (char)('0' + v % 10);
    while ((v /= 10) && n < 10);
    while (n && k < cap - 2)
        out[k++] = d[--n];
    if (k < cap - 1)
        out[k++] = unit;
    out[k] = 0;
}

void aprs_age_text(uint32_t s, char *out, int cap)
{
    if (cap < 1)
        return;
    if (s < 60)
        put_num(out, cap, s, 's');
    else if (s < 3600)
        put_num(out, cap, s / 60, 'm');
    else if (s < 86400)
        put_num(out, cap, s / 3600, 'h');
    else
        put_num(out, cap, s / 86400, 'd');
}

const char *aprs_compass(int deg)
{
    static const char *const name[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };

    deg %= 360;
    if (deg < 0)
        deg += 360;
    return name[(deg + 22) / 45 % 8];
}

uint32_t aprs_scale_step(uint32_t m_per_px, int steps)
{
    static const uint8_t mant[3] = { 1, 2, 5 };
    uint32_t s = 1, list[32];
    int i = 0, at = 0, n = 0;

    /* the steps from MIN to MAX */
    while (n < 32) {
        uint32_t v = s * mant[i];

        if (v > APRS_SCALE_MAX)
            break;
        if (v >= APRS_SCALE_MIN)
            list[n++] = v;
        if (++i == 3) {
            i = 0;
            s *= 10;
        }
    }
    for (int k = 0; k < n; k++)         /* the nearest at or under @m_per_px */
        if (list[k] <= m_per_px)
            at = k;
    at += steps;
    if (at < 0)
        at = 0;
    if (at > n - 1)
        at = n - 1;
    return list[at];
}

void aprs_order(const uint32_t *key, int n, uint16_t *order)
{
    for (int i = 0; i < n; i++) {
        int j = i;

        while (j > 0 && key[order[j - 1]] > key[i]) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = (uint16_t)i;
    }
}
