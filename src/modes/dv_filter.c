/* The digital voice modes' receive filters and what was heard: see
 * dv_filter.h. No OS, no hardware: also built on the PC (tests/test_dv_filter.c). */
#include "dv_filter.h"
#include "lib.h"
#include "settings.h"

/* everything played, as before the filters, until the settings are read */
struct dv_filter dv_filter = { -1, 0, 0, 0, -1, 0, -1 };
struct dv_heard dv_heard[DVF_N] = {
    { .code = -1 }, { .code = -1 }, { .code = -1 }, { .code = -1 }, { .code = -1 },
};

/* ---- the checks ---- */

int dvf_dmr_ts_ok(const struct dv_filter *f, int ts)
{
    return f->dmr_ts != 1 && f->dmr_ts != 2 ? 1 : ts == f->dmr_ts - 1;
}

int dvf_dmr_cc_ok(const struct dv_filter *f, int cc)
{
    return f->dmr_cc < 0 || cc == f->dmr_cc;
}

int dvf_dmr_tg_on(const struct dv_filter *f)
{
    return f->dmr_tg != 0;
}

int dvf_dmr_lc_ok(const struct dv_filter *f, int group, uint32_t dst)
{
    return !f->dmr_tg || (group && dst == f->dmr_tg);
}

int dvf_ysf_ok(const struct dv_filter *f, int dgid)
{
    return f->ysf_dgid <= 0 || dgid == f->ysf_dgid;
}

int dvf_p25_ok(const struct dv_filter *f, int nac)
{
    return f->p25_nac < 0 || f->p25_nac == DVF_P25_NAC_ANY || f->p25_nac == DVF_P25_NAC_ANY + 1
           || nac == f->p25_nac;
}

int dvf_nxdn_ok(const struct dv_filter *f, int ran)
{
    return f->nxdn_ran <= 0 || ran == f->nxdn_ran;
}

int dvf_m17_ok(const struct dv_filter *f, int can)
{
    return f->m17_can < 0 || can == f->m17_can;
}

/* M17's TYPE (bytes 12, 13, big endian): bits 7..10 the CAN */
int dvf_m17_can(const uint8_t *lsf)
{
    return ((lsf[12] & 7) << 1) | (lsf[13] >> 7);
}

/* ---- what was heard ---- */

static struct dv_heard *heard(int mode)
{
    return mode >= 0 && mode < DVF_N ? &dv_heard[mode] : 0;
}

void dvf_heard_code(int mode, int code)
{
    struct dv_heard *h = heard(mode);

    if (h && h->code != code) {
        h->code = code;
        h->seen++;
    }
}

void dvf_heard_ts(int ts)
{
    struct dv_heard *h = &dv_heard[DVF_DMR];

    if (h->ts != ts) {
        h->ts = ts;
        h->seen++;
    }
}

void dvf_heard_ids(int mode, int group, uint32_t src, uint32_t dst)
{
    struct dv_heard *h = heard(mode);

    if (h && (!h->ids || h->src != src || h->dst != dst || h->group != !!group)) {
        h->ids = 1;
        h->src = src;
        h->dst = dst;
        h->group = !!group;
        h->seen++;
    }
}

void dvf_heard_call(int mode, int dst, const char *s)
{
    struct dv_heard *h = heard(mode);
    char *to;
    int i;

    if (!h || !s)
        return;
    to = dst ? h->dst_call : h->src_call;
    for (i = 0; i < DVF_CALL_LEN - 1 && s[i]; i++)
        to[i] = s[i] >= 0x20 && s[i] < 0x7F ? s[i] : '?';
    to[i] = 0;
    h->seen++;
}

void dvf_heard_pass(int mode, int passed)
{
    struct dv_heard *h = heard(mode);

    if (!h)
        return;
    if (passed)
        h->passed++;
    else
        h->blocked++;
    h->seen++;
}

/* ---- the settings ---- */

/* the fields' ranges: "any", then lo..hi */
static const struct { int any, lo, hi; } range[DVF_F_N] = {
    [DVF_F_DMR_CC] = { -1, 0, 15 },
    [DVF_F_DMR_TS] = { 0, 1, 2 },
    [DVF_F_DMR_TG] = { 0, 1, (int)DVF_DMR_TG_MAX },
    [DVF_F_YSF_DGID] = { 0, 1, 99 },
    [DVF_F_P25_NAC] = { -1, 0, 0xFFF },
    [DVF_F_NXDN_RAN] = { 0, 1, 63 },
    [DVF_F_M17_CAN] = { -1, 0, 15 },
};

int dvf_any(int field)
{
    return field >= 0 && field < DVF_F_N ? range[field].any : 0;
}

static int fit(int field, int v)
{
    if (field < 0 || field >= DVF_F_N)
        return 0;
    return v >= range[field].lo && v <= range[field].hi ? v : range[field].any;
}

int dvf_get(const struct dv_filter *f, int field)
{
    switch (field) {
    case DVF_F_DMR_CC:   return f->dmr_cc;
    case DVF_F_DMR_TS:   return f->dmr_ts;
    case DVF_F_DMR_TG:   return (int)f->dmr_tg;
    case DVF_F_YSF_DGID: return f->ysf_dgid;
    case DVF_F_P25_NAC:  return f->p25_nac;
    case DVF_F_NXDN_RAN: return f->nxdn_ran;
    case DVF_F_M17_CAN:  return f->m17_can;
    default:             return 0;
    }
}

void dvf_set(struct dv_filter *f, int field, int v)
{
    v = fit(field, v);
    switch (field) {
    case DVF_F_DMR_CC:   f->dmr_cc = v; break;
    case DVF_F_DMR_TS:   f->dmr_ts = v; break;
    case DVF_F_DMR_TG:   f->dmr_tg = (uint32_t)v; break;
    case DVF_F_YSF_DGID: f->ysf_dgid = v; break;
    case DVF_F_P25_NAC:  f->p25_nac = v; break;
    case DVF_F_NXDN_RAN: f->nxdn_ran = v; break;
    case DVF_F_M17_CAN:  f->m17_can = v; break;
    default: break;
    }
}

/* any, lo .. hi as a ring of hi - lo + 2 places */
int dvf_step(int field, int v, int steps)
{
    long long n, k;

    if (field < 0 || field >= DVF_F_N)
        return 0;
    n = (long long)range[field].hi - range[field].lo + 2;
    v = fit(field, v);
    k = v == range[field].any ? 0 : (long long)v - range[field].lo + 1;
    k = ((k + steps) % n + n) % n;
    return k ? (int)(range[field].lo + k - 1) : range[field].any;
}

int dvf_use_heard(struct dv_filter *f, int field, const struct dv_heard *h)
{
    int v;

    switch (field) {
    case DVF_F_DMR_TS:
        if (h->ts != 1 && h->ts != 2)
            return 0;
        v = h->ts;
        break;
    case DVF_F_DMR_TG:
        if (!h->ids || !h->group || !h->dst || h->dst > DVF_DMR_TG_MAX)
            return 0;
        v = (int)h->dst;
        break;
    default:
        if (field < 0 || field >= DVF_F_N || h->code < range[field].lo || h->code > range[field].hi)
            return 0;
        v = h->code;
        break;
    }
    dvf_set(f, field, v);
    return 1;
}

void dvf_text(int field, int v, char *out, int size)
{
    if (size <= 0)
        return;
    v = fit(field, v);
    if (field == DVF_F_DMR_TS && v == 0)
        format(out, size, "BOTH");
    else if (field == DVF_F_YSF_DGID && v == 0)
        format(out, size, "ALL");
    else if (field >= 0 && field < DVF_F_N && v == range[field].any)
        format(out, size, "ANY");
    else if (field == DVF_F_P25_NAC)
        format(out, size, v == DVF_P25_NAC_ANY || v == DVF_P25_NAC_ANY + 1 ? "%03X any" : "%03X", v);
    else
        format(out, size, "%d", v);
}

/* the settings keep "any" as 0: CC, NAC and CAN one up */
void dvf_load(struct dv_filter *f, const struct settings *s)
{
    dvf_set(f, DVF_F_DMR_CC, s->dv_dmr_cc ? s->dv_dmr_cc - 1 : -1);
    dvf_set(f, DVF_F_DMR_TS, s->dv_dmr_ts);
    dvf_set(f, DVF_F_DMR_TG, s->dv_dmr_tg <= DVF_DMR_TG_MAX ? (int)s->dv_dmr_tg : 0);
    dvf_set(f, DVF_F_YSF_DGID, s->dv_ysf_dgid);
    dvf_set(f, DVF_F_P25_NAC, s->dv_p25_nac ? s->dv_p25_nac - 1 : -1);
    dvf_set(f, DVF_F_NXDN_RAN, s->dv_nxdn_ran);
    dvf_set(f, DVF_F_M17_CAN, s->dv_m17_can ? s->dv_m17_can - 1 : -1);
}

void dvf_store(const struct dv_filter *f, struct settings *s)
{
    s->dv_dmr_cc = (uint8_t)(f->dmr_cc < 0 ? 0 : f->dmr_cc + 1);
    s->dv_dmr_ts = (uint8_t)f->dmr_ts;
    s->dv_dmr_tg = f->dmr_tg;
    s->dv_ysf_dgid = (uint8_t)f->ysf_dgid;
    s->dv_p25_nac = (uint16_t)(f->p25_nac < 0 ? 0 : f->p25_nac + 1);
    s->dv_nxdn_ran = (uint8_t)f->nxdn_ran;
    s->dv_m17_can = (uint8_t)(f->m17_can < 0 ? 0 : f->m17_can + 1);
}
