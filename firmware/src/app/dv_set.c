/* SET > DV Set's receive side: see dv_set.h */
#include "dv_set.h"

struct dv_rx_cfg dv_rx_cfg;
struct dv_rx_seen dv_rx_seen;

static int up(int c)
{
    return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
}

/* @s's length without its trailing spaces; -1 past @max */
static int trimmed(const char *s, int max)
{
    int n = 0, k = 0;

    for (; s[n]; n++) {
        if (n > max + 8)                /* far too long: not a field */
            return -1;
        if (s[n] != ' ')
            k = n + 1;
    }
    return k > max ? -1 : k;
}

/* @a (@an characters) and @b (@bn) the same, case ignored */
static int same_n(const char *a, int an, const char *b, int bn)
{
    if (an != bn || an <= 0)
        return 0;
    for (int i = 0; i < an; i++)
        if (up(a[i] & 0xFF) != up(b[i] & 0xFF))
            return 0;
    return 1;
}

int dv_to_me(const char *ur, const char *my)
{
    int un, mn, slash = -1;

    if (!ur || !my)
        return 0;
    while (*my == ' ')
        my++;
    un = trimmed(ur, DV_CALL_LEN);
    mn = trimmed(my, 15);
    if (un <= 0 || mn <= 0)
        return 0;
    if (same_n(ur, un, my, mn))
        return 1;
    for (int i = 0; i < mn; i++)
        if (my[i] == '/') {
            slash = i;
            break;
        }
    if (slash < 0)
        return 0;
    return same_n(ur, un, my, slash) || same_n(ur, un, my + slash + 1, mn - slash - 1);
}

int dv_sql_open(int dsql, const char *ur, const char *my, int flag1)
{
    if (dsql != DV_DSQL_CSQL)
        return 1;
    if (flag1 & (DV_FLAG_BK | DV_FLAG_EMR))
        return 1;
    return dv_to_me(ur, my);
}

static int by_text(int mode)
{
    return mode == CALL_DSTAR || mode == CALL_YSF || mode == CALL_M17;
}

int dv_same_caller(const struct call_entry *a, const struct call_entry *b)
{
    if (!a || !b || a->mode != b->mode)
        return 0;
    if (by_text(a->mode)) {
        const char *x = a->text[CALL_T_SRC], *y = b->text[CALL_T_SRC];

        return same_n(x, trimmed(x, CALL_TEXT_MAX), y, trimmed(y, CALL_TEXT_MAX));
    }
    return a->have_ids && b->have_ids && a->src == b->src;
}

int dv_reply_due(const struct call_entry *e, const char *my)
{
    return e && e->mode == CALL_DSTAR && dv_to_me(e->text[CALL_T_DST], my);
}

int dv_keep_latest(struct call_entry *list, int n, const struct call_entry *e)
{
    int k = 0;

    if (!list || n <= 0)
        return 0;
    if (n > CALL_LOG_N)
        n = CALL_LOG_N;
    for (int i = 0; i < n; i++) {
        if (dv_same_caller(&list[i], e))
            continue;
        if (k != i)
            list[k] = list[i];
        k++;
    }
    return k;
}

const int dv_rpt_shift_khz[DV_RPT_SHIFTS] = { -600, 600, -1600, 1600, -5000, 5000 };

uint32_t dv_rpt_input(uint32_t hz, int shift)
{
    int64_t in;

    if (shift < 0 || shift >= DV_RPT_SHIFTS)
        shift = 0;
    if (!hz)
        return 0;
    in = (int64_t)hz + (int64_t)dv_rpt_shift_khz[shift] * 1000;
    return in <= 0 || in > 4000000000LL ? 0 : (uint32_t)in;
}

void dv_set_apply(int dsql, const char *my)
{
    int i = 0;

    dv_rx_cfg.seq++;                    /* odd: being changed */
    dv_rx_cfg.dsql = (uint8_t)(dsql >= 0 && dsql < DV_DSQL_N ? dsql : DV_DSQL_OFF);
    for (; my && my[i] && i < (int)sizeof dv_rx_cfg.my - 1; i++)
        dv_rx_cfg.my[i] = my[i];
    for (; i < (int)sizeof dv_rx_cfg.my; i++)
        dv_rx_cfg.my[i] = 0;
    dv_rx_cfg.seq++;
}

void dv_set_read(int *dsql, char my[16])
{
    for (int tries = 0; tries < 8; tries++) {
        uint32_t s = dv_rx_cfg.seq;

        if (s & 1)
            continue;
        *dsql = dv_rx_cfg.dsql;
        for (int i = 0; i < 16; i++)
            my[i] = dv_rx_cfg.my[i];
        my[15] = 0;
        if (dv_rx_cfg.seq == s)
            return;
    }
    *dsql = DV_DSQL_OFF;                /* never settled: as OFF (heard) */
    my[0] = 0;
}
