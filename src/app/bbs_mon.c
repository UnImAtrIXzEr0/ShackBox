/* The BBS's monitor: see bbs_mon.h */
#include "bbs_mon.h"
#include "lib.h"

static int up(int c)
{
    return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
}

static int alnum(int c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

void bbs_mon_init(struct bbs_mon *m)
{
    memset(m, 0, sizeof *m);
}

/* ------------------------------------------------------------ calls */

int bbs_call_make(const char *mycall, int ssid, char *out)
{
    int n = 0;

    out[0] = 0;
    if (!mycall || !mycall[0])
        return -1;
    while (mycall[n] && mycall[n] != '-') {
        if (n >= 6 || !alnum(mycall[n]))
            return -2;
        n++;
    }
    if (!n)
        return -2;
    if (ssid < 0 || ssid > 15)
        ssid = 0;
    for (int i = 0; i < n; i++)
        out[i] = (char)up(mycall[i]);
    out[n] = 0;
    if (ssid)
        format(out + n, BBS_CALL - n, "-%d", ssid);
    return 0;
}

/* a call's base length and SSID (0 none), or -1 if it is not a call */
static int call_parts(const char *a, int alen, int *base)
{
    int n = 0, ssid = 0, digits = 0;

    while (n < alen && a[n] != '-') {
        if (!alnum(a[n]) || n >= 6)
            return -1;
        n++;
    }
    if (!n)
        return -1;
    *base = n;
    if (n == alen)
        return 0;
    for (int i = n + 1; i < alen; i++) {
        if (a[i] < '0' || a[i] > '9' || ++digits > 2)
            return -1;
        ssid = ssid * 10 + (a[i] - '0');
    }
    return digits && ssid <= 15 ? ssid : -1;
}

int bbs_call_same(const char *a, int alen, const char *b)
{
    int an, bn, as, bs;

    if (!a || !b || alen <= 0)
        return 0;
    as = call_parts(a, alen, &an);
    bs = call_parts(b, (int)strlen(b), &bn);
    if (as < 0 || bs < 0 || an != bn || as != bs)
        return 0;
    for (int i = 0; i < an; i++)
        if (up(a[i]) != up(b[i]))
            return 0;
    return 1;
}

/* ------------------------------------------------------------ TNC2 */

/* @n bytes at @s into @out (BBS_CALL): 0, or -1 if too long or empty */
static int copy_call(char *out, const char *s, int n)
{
    if (n <= 0 || n >= BBS_CALL)
        return -1;
    for (int i = 0; i < n; i++) {
        if ((unsigned char)s[i] <= ' ' || (unsigned char)s[i] >= 0x7F)
            return -1;
        out[i] = s[i];
    }
    out[n] = 0;
    return 0;
}

int bbs_tnc2_split(const char *t, int len, struct bbs_tnc2 *out)
{
    int gt = -1, colon = -1, end_dst;

    out->src[0] = out->dst[0] = 0;
    out->info_len = 0;
    if (!t || len <= 0)
        return -1;
    for (int i = 0; i < len; i++) {
        if (t[i] == '>' && gt < 0)
            gt = i;
        if (t[i] == ':' && gt >= 0) {
            colon = i;
            break;
        }
    }
    if (gt < 0 || colon < 0)
        return -1;
    end_dst = gt + 1;
    while (end_dst < colon && t[end_dst] != ',')
        end_dst++;
    if (copy_call(out->src, t, gt) || copy_call(out->dst, t + gt + 1, end_dst - gt - 1)) {
        out->src[0] = out->dst[0] = 0;
        return -1;
    }
    out->info_len = len - colon - 1;
    return 0;
}

/* ------------------------------------------------------------ the monitor */

int bbs_mon_frame(struct bbs_mon *m, const char *tnc2, int len, const char *call, int answer,
                  uint32_t now_s, int utc_min)
{
    struct bbs_tnc2 f;
    struct bbs_heard *h;
    int to_us = 0, n = 0, k;

    if (!tnc2 || len < 0)
        return 0;
    m->frames++;
    if (!bbs_tnc2_split(tnc2, len, &f) && call && call[0])
        to_us = bbs_call_same(f.dst, (int)strlen(f.dst), call) &&
                !bbs_call_same(f.src, (int)strlen(f.src), call);
    /* the line, newest first */
    if (m->n_heard > BBS_HEARD || m->n_heard < 0)
        m->n_heard = BBS_HEARD;
    k = m->n_heard < BBS_HEARD ? m->n_heard : BBS_HEARD - 1;
    memmove(&m->heard[1], &m->heard[0], (unsigned)k * sizeof m->heard[0]);
    m->n_heard = k + 1;
    h = &m->heard[0];
    h->at_s = now_s;
    h->utc_min = (int16_t)(utc_min >= 0 && utc_min < 1440 ? utc_min : -1);
    h->to_us = (uint8_t)to_us;
    for (int i = 0; i < len && n < BBS_LINE; i++) {
        unsigned char c = (unsigned char)tnc2[i];

        h->line[n++] = c >= 0x20 && c < 0x7F ? (char)c : '.';
    }
    h->line[n] = 0;
    if (!to_us || f.info_len)
        return 0;
    /* a connect request: the same caller's retries are one */
    if (m->n_tries > BBS_TRIES || m->n_tries < 0)
        m->n_tries = BBS_TRIES;
    for (int i = 0; i < m->n_tries; i++) {
        struct bbs_try t = m->tries[i];

        if (!bbs_call_same(t.from, (int)strlen(t.from), f.src) || now_s - t.last_s > BBS_TRY_GAP_S)
            continue;
        if (t.count < 0xFFFF)
            t.count++;
        t.last_s = now_s;
        t.utc_min = h->utc_min;
        t.answer = (uint8_t)!!answer;
        memmove(&m->tries[1], &m->tries[0], (unsigned)i * sizeof m->tries[0]);
        m->tries[0] = t;
        return 1;
    }
    k = m->n_tries < BBS_TRIES ? m->n_tries : BBS_TRIES - 1;
    memmove(&m->tries[1], &m->tries[0], (unsigned)k * sizeof m->tries[0]);
    m->n_tries = k + 1;
    memset(&m->tries[0], 0, sizeof m->tries[0]);
    m->tries[0].first_s = m->tries[0].last_s = now_s;
    m->tries[0].utc_min = h->utc_min;
    m->tries[0].count = 1;
    m->tries[0].answer = (uint8_t)!!answer;
    memcpy(m->tries[0].from, f.src, sizeof f.src);
    m->requests++;
    return 1;
}

/* ------------------------------------------------------------ the band lock */

int bbs_band_allowed(uint32_t hz)
{
    static const uint32_t ranges[][2] = {       /* policy.rs DEFAULT_ALLOWED */
        { 50100000u, 54000000u },
        { 144100000u, 148000000u },
        { 222000000u, 225000000u },
        { 430000000u, 450000000u },
        { 902000000u, 928000000u },
    };

    for (unsigned i = 0; hz && i < sizeof ranges / sizeof ranges[0]; i++)
        if (hz >= ranges[i][0] && hz <= ranges[i][1])
            return 1;
    return 0;
}

int bbs_band_reason(uint32_t hz, int allowed)
{
    if (!hz)
        return BBS_BAND_UNKNOWN;
    if (allowed)
        return BBS_BAND_OK;
    return hz < 50000000u ? BBS_BAND_HF : BBS_BAND_OUTSIDE;
}

const char *bbs_band_text(int reason)
{
    switch (reason) {
    case BBS_BAND_OK:
        return "allowed for unattended operation";
    case BBS_BAND_UNKNOWN:
        return "not allowed: the frequency is not known";
    case BBS_BAND_HF:
        return "not allowed: below 6 m (HF is off until ranges are added)";
    default:
        return "not allowed: outside the allowed segments (6 m and up)";
    }
}

void bbs_utc_text(char *out, int utc_min)
{
    if (utc_min < 0 || utc_min >= 1440) {
        out[0] = 0;
        return;
    }
    out[0] = (char)('0' + utc_min / 600);
    out[1] = (char)('0' + utc_min / 60 % 10);
    out[2] = ':';
    out[3] = (char)('0' + utc_min % 60 / 10);
    out[4] = (char)('0' + utc_min % 10);
    out[5] = 0;
}
