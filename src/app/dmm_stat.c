/* What the DMM's readings make: see dmm_stat.h */
#include "dmm_stat.h"
#include "lib.h"

#define CLAMP (INT64_MAX / 4)           /* values kept inside this: the sums below do not overflow */

static int64_t clamp(int64_t x)
{
    return x > CLAMP ? CLAMP : x < -CLAMP ? -CLAMP : x;
}

void dmm_stats_reset(struct dmm_stats *s)
{
    memset(s, 0, sizeof *s);
}

void dmm_stats_put(struct dmm_stats *s, int fam, int64_t nano)
{
    int64_t d;

    nano = clamp(nano);
    if (s->n && s->fam != fam)
        dmm_stats_reset(s);             /* another quantity: start again */
    s->fam = (uint8_t)fam;
    if (!s->n) {
        s->n = 1;
        s->min = s->max = s->mean = nano;
        s->rem = 0;
        return;
    }
    if (s->n == 0xFFFFFFFFu)
        return;
    s->n++;
    if (nano < s->min)
        s->min = nano;
    if (nano > s->max)
        s->max = nano;
    /* mean += (x - mean) / n, the remainder carried */
    d = nano - s->mean + s->rem;
    s->mean += d / (int64_t)s->n;
    s->rem = d % (int64_t)s->n;
}

void dmm_trend_reset(struct dmm_trend *t)
{
    t->w = t->n = 0;
    t->fam = 0;
}

void dmm_trend_put(struct dmm_trend *t, int fam, int64_t nano)
{
    if (nano != DMM_GAP) {
        if (t->n && t->fam != fam)
            dmm_trend_reset(t);
        t->fam = (uint8_t)fam;
        nano = clamp(nano);
    }
    t->v[t->w] = nano;
    t->w = (uint16_t)((t->w + 1) % DMM_TREND_N);
    if (t->n < DMM_TREND_N)
        t->n++;
}

int dmm_trend_get(const struct dmm_trend *t, int64_t *out, int max)
{
    int n = t->n < max ? t->n : max;
    int start = (t->w + DMM_TREND_N - n) % DMM_TREND_N;

    for (int i = 0; i < n; i++)
        out[i] = t->v[(start + i) % DMM_TREND_N];
    return n;
}

int dmm_trend_range(const int64_t *v, int n, int64_t *lo, int64_t *hi)
{
    int have = 0;

    for (int i = 0; i < n; i++) {
        if (v[i] == DMM_GAP)
            continue;
        if (!have || v[i] < *lo)
            *lo = v[i];
        if (!have || v[i] > *hi)
            *hi = v[i];
        have = 1;
    }
    return have;
}

static int64_t abs64(int64_t x)
{
    return x < 0 ? -x : x;
}

int dmm_alarm_check(struct dmm_alarm *a, int fam, int64_t nano, int ol)
{
    int was = a->state, now;

    if (!a->on || fam != a->fam || (!a->have_hi && !a->have_lo)) {
        a->state = DMM_AL_IN;
        return 0;
    }
    nano = clamp(nano);
    if (a->have_hi && (ol || nano > a->hi))
        now = DMM_AL_HIGH;
    else if (a->have_lo && !ol && nano < a->lo)
        now = DMM_AL_LOW;
    else if (was == DMM_AL_HIGH && nano > a->hi - abs64(a->hi) / 200)
        now = DMM_AL_HIGH;              /* not yet back in by the margin */
    else if (was == DMM_AL_LOW && nano < a->lo + abs64(a->lo) / 200)
        now = DMM_AL_LOW;
    else
        now = DMM_AL_IN;
    a->state = (int8_t)now;
    return now != was && now != DMM_AL_IN ? now : 0;
}

int64_t dmm_step(int64_t ref)
{
    int64_t a = abs64(clamp(ref)), step = 1;

    if (a < 100000000)                  /* under 0.1 of the base: 10^-3 of it */
        return 1000000;
    while (a >= 1000) {
        a /= 10;
        step *= 10;
    }
    return step;
}

void dmm_csv_name(char *out, int year, int month, int day)
{
    if (year <= 0)
        format(out, 13, "%s", SDP_DMM_NOTIME);
    else
        format(out, 13, "%04d%02d%02d.CSV", year % 10000, month % 100, day % 100);
}

int dmm_csv_row(char *out, int size, const char *utc, uint32_t up_s, const struct dmm_reading *r)
{
    char flags[48];
    int n;

    dmm_flags_text(flags, sizeof flags, r->flags, ';');
    n = format(out, size, "%s,%lu,%s,%s,%s,%s,%s\r\n", utc, (unsigned long)up_s, r->val, dmm_unit_name(r->unit),
               dmm_fn_name(r->fn), flags, r->meter);
    return n < size ? n : 0;
}
