/*
 * DMM1 line formatting, the reading hub and the TCP request parser.
 * Our own design (the DMM1 protocol is ShackBox's); no outside code.
 *
 * SPDX-License-Identifier: MIT
 */
#include "dmm_core.h"

#include <stdio.h>
#include <string.h>

static const char *const FN_NAMES[DMM_FN_COUNT] = {
    "VDC", "VAC", "ADC", "AAC", "OHM", "CAP", "HZ", "DUTY",
    "TEMPC", "TEMPF", "DIODE", "CONT", "NCV", "OTHER",
};

const char *dmm_fn_name(dmm_fn_t fn)
{
    if ((unsigned)fn >= DMM_FN_COUNT)
        return "OTHER";
    return FN_NAMES[fn];
}

/* ---- Units ----------------------------------------------------------------- */

static const struct {
    uint8_t base;
    int8_t exp;
    const char *txt;
} UNITS[] = {
    {DMM_BASE_V, 0, "V"},        {DMM_BASE_V, -3, "mV"},
    {DMM_BASE_A, 0, "A"},        {DMM_BASE_A, -3, "mA"},
    {DMM_BASE_A, -6, "uA"},      {DMM_BASE_OHM, 0, "ohm"},
    {DMM_BASE_OHM, 3, "kohm"},   {DMM_BASE_OHM, 6, "Mohm"},
    {DMM_BASE_FARAD, -9, "nF"},  {DMM_BASE_FARAD, -6, "uF"},
    {DMM_BASE_FARAD, -3, "mF"},  {DMM_BASE_HZ, 0, "Hz"},
    {DMM_BASE_HZ, 3, "kHz"},     {DMM_BASE_HZ, 6, "MHz"},
    {DMM_BASE_PCT, 0, "%"},      {DMM_BASE_DEGC, 0, "C"},
    {DMM_BASE_DEGF, 0, "F"},
};

#define MAX_DECIMALS 12

const char *dmm_normalize_unit(dmm_reading_t *r)
{
    if (!r)
        return NULL;
    int best = -1, bestd = 0, bestad = 0;
    for (size_t i = 0; i < sizeof(UNITS) / sizeof(UNITS[0]); i++) {
        if (UNITS[i].base != r->base)
            continue;
        int d = UNITS[i].exp - r->exp10;
        int ad = d < 0 ? -d : d;
        /* closest; on a tie the larger unit */
        if (best < 0 || ad < bestad || (ad == bestad && d > bestd)) {
            best = (int)i;
            bestd = d;
            bestad = ad;
        }
    }
    if (best < 0)
        return NULL;
    if (bestd == 0 || r->overload) {
        r->exp10 = UNITS[best].exp;
        return UNITS[best].txt;
    }
    /* value stays the same: v * 10^exp = v' * 10^target */
    int dec = (int)r->decimals + bestd;
    int32_t m = r->mant;
    while (dec < 0) {
        if (m > 214748364 || m < -214748364)
            return NULL;
        m *= 10;
        dec++;
    }
    if (dec > MAX_DECIMALS)
        return NULL;
    r->mant = m;
    r->decimals = (uint8_t)dec;
    r->exp10 = UNITS[best].exp;
    return UNITS[best].txt;
}

/* ---- Formatting -------------------------------------------------------- */

static void sanitize_name(const char *in, char out[DMM_NAME_MAX + 1])
{
    size_t k = 0;
    if (in) {
        for (size_t i = 0; in[i] && k < DMM_NAME_MAX; i++) {
            char c = in[i];
            int ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                     (c >= '0' && c <= '9') || c == '.' || c == '_' ||
                     c == '+' || c == '-';
            out[k++] = ok ? c : '_';
        }
    }
    if (k == 0) {
        memcpy(out, "meter", 6);
        return;
    }
    out[k] = 0;
}

/* value text into v (>= 24 bytes); returns length or 0 */
static size_t fmt_value(int32_t mant, unsigned dec, char *v)
{
    if (dec > MAX_DECIMALS)
        return 0;
    uint32_t mag = mant < 0 ? (uint32_t)(-(int64_t)mant) : (uint32_t)mant;
    char dig[24];
    size_t nd = 0;
    do {
        dig[nd++] = (char)('0' + mag % 10u);
        mag /= 10u;
    } while (mag);
    while (nd < dec + 1u)
        dig[nd++] = '0';
    size_t k = 0;
    if (mant < 0)
        v[k++] = '-';
    for (size_t i = nd; i-- > 0;) {
        v[k++] = dig[i];
        if (dec && i == dec)
            v[k++] = '.';
    }
    v[k] = 0;
    return k;
}

static size_t finish(int n, char *buf, size_t cap)
{
    if (n <= 0 || (size_t)n >= cap || (size_t)n > DMM_LINE_MAX) {
        if (cap)
            buf[0] = 0;
        return 0;
    }
    return (size_t)n;
}

size_t dmm_format_ok(uint32_t seq, const char *meter, const dmm_reading_t *r,
                     char *buf, size_t cap)
{
    if (!buf || !cap)
        return 0;
    buf[0] = 0;
    if (!r)
        return 0;
    dmm_reading_t rr = *r;
    const char *unit = dmm_normalize_unit(&rr);
    if (!unit || (unsigned)rr.fn >= DMM_FN_COUNT)
        return 0;

    char val[24];
    if (rr.overload) {
        memcpy(val, "OL", 3);
    } else if (!fmt_value(rr.mant, rr.decimals, val)) {
        return 0;
    }

    char flags[40];
    size_t fk = 0;
    static const struct {
        uint8_t bit;
        const char *txt;
    } FL[] = {
        {DMM_F_AUTO, "AUTO"}, {DMM_F_HOLD, "HOLD"}, {DMM_F_REL, "REL"},
        {DMM_F_MIN, "MIN"},   {DMM_F_MAX, "MAX"},   {DMM_F_LOWBAT, "LOWBAT"},
    };
    for (size_t i = 0; i < sizeof(FL) / sizeof(FL[0]); i++) {
        if (!(rr.flags & FL[i].bit))
            continue;
        size_t l = strlen(FL[i].txt);
        if (fk)
            flags[fk++] = ',';
        memcpy(flags + fk, FL[i].txt, l);
        fk += l;
    }
    if (!fk)
        flags[fk++] = '-';
    flags[fk] = 0;

    char name[DMM_NAME_MAX + 1];
    sanitize_name(meter, name);

    int n = snprintf(buf, cap,
                     "DMM1 seq=%lu ok=1 meter=%s fn=%s val=%s unit=%s flags=%s\n",
                     (unsigned long)seq, name, dmm_fn_name(rr.fn), val, unit,
                     flags);
    return finish(n, buf, cap);
}

size_t dmm_format_fail(uint32_t seq, dmm_why_t why, char *buf, size_t cap)
{
    if (!buf || !cap)
        return 0;
    const char *w = why == DMM_WHY_NO_METER ? "no-meter"
                    : why == DMM_WHY_STALE  ? "stale"
                                            : "error";
    int n = snprintf(buf, cap, "DMM1 seq=%lu ok=0 why=%s\n",
                     (unsigned long)seq, w);
    return finish(n, buf, cap);
}

/* ---- Hub ------------------------------------------------------------------ */

size_t dmm_hub_sizeof(void)
{
    return sizeof(dmm_hub_t);
}

void dmm_hub_init(dmm_hub_t *h)
{
    if (!h)
        return;
    memset(h, 0, sizeof(*h));
    sanitize_name(NULL, h->name);
}

void dmm_hub_connected(dmm_hub_t *h, const char *name, uint32_t now_ms)
{
    if (!h)
        return;
    h->connected = 1;
    h->have = 0;
    h->bad = 0;
    h->last_ms = now_ms;
    sanitize_name(name, h->name);
}

void dmm_hub_disconnected(dmm_hub_t *h)
{
    if (!h)
        return;
    h->connected = 0;
    h->have = 0;
    h->bad = 0;
}

void dmm_hub_reading(dmm_hub_t *h, const dmm_reading_t *r, uint32_t now_ms)
{
    if (!h || !r)
        return;
    h->rd = *r;
    h->have = 1;
    h->bad = 0;
    h->last_ms = now_ms;
    h->seq++;
}

void dmm_hub_bad_frame(dmm_hub_t *h, uint32_t now_ms)
{
    if (!h)
        return;
    h->have = 1;
    h->bad = 1;
    h->last_ms = now_ms;
}

int dmm_hub_frame(dmm_hub_t *h, dmm_family_t fam, const uint8_t *f, size_t n,
                  uint32_t now_ms)
{
    if (!h)
        return DMM_E_ARG;
    dmm_reading_t r;
    int rc = dmm_decode(fam, f, n, &r, NULL);
    if (rc == DMM_OK)
        dmm_hub_reading(h, &r, now_ms);
    else
        dmm_hub_bad_frame(h, now_ms);
    return rc;
}

size_t dmm_hub_line(const dmm_hub_t *h, uint32_t now_ms, char *buf,
                    size_t cap)
{
    if (!buf || !cap)
        return 0;
    if (!h || !h->connected)
        return dmm_format_fail(h ? h->seq : 0, DMM_WHY_NO_METER, buf, cap);
    if (!h->have || (uint32_t)(now_ms - h->last_ms) >= DMM_STALE_MS)
        return dmm_format_fail(h->seq, DMM_WHY_STALE, buf, cap);
    if (h->bad)
        return dmm_format_fail(h->seq, DMM_WHY_ERROR, buf, cap);
    size_t n = dmm_format_ok(h->seq, h->name, &h->rd, buf, cap);
    if (!n)
        n = dmm_format_fail(h->seq, DMM_WHY_ERROR, buf, cap);
    return n;
}

/* ---- Connection --------------------------------------------------------- */

size_t dmm_conn_sizeof(void)
{
    return sizeof(dmm_conn_t);
}

void dmm_conn_init(dmm_conn_t *c)
{
    if (c)
        memset(c, 0, sizeof(*c));
}

size_t dmm_conn_feed(dmm_conn_t *c, const dmm_hub_t *h, uint32_t now_ms,
                     const uint8_t *in, size_t n, char *out, size_t cap,
                     size_t *consumed)
{
    size_t w = 0, i = 0;
    if (!c || (!in && n) || (!out && cap)) {
        if (consumed)
            *consumed = 0;
        return 0;
    }
    if (c->len > DMM_REQ_MAX)
        c->len = 0;
    for (; i < n; i++) {
        uint8_t ch = in[i];
        if (ch == '\n') {
            if (!c->discarding) {
                size_t l = c->len;
                if (l && c->line[l - 1] == '\r')
                    l--;
                if (l == 1 && c->line[0] == 'R') {
                    if (cap - w < DMM_LINE_MAX + 1)
                        break; /* leave this '\n' for the next call */
                    w += dmm_hub_line(h, now_ms, out + w, cap - w);
                }
            }
            c->len = 0;
            c->discarding = 0;
        } else if (c->discarding) {
            /* skip the rest of an overlong line */
        } else if (c->len >= DMM_REQ_MAX) {
            c->discarding = 1;
            c->len = 0;
        } else {
            c->line[c->len++] = (char)ch;
        }
    }
    if (consumed)
        *consumed = i;
    return w;
}
