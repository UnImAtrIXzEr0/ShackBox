/* dv_set.c: "addressed to me", the digital squelch (CSQL), the same
 * caller, RX HISTORY latest only, and the settings handed to the receiver */
#include "host.h"
#include "lib.h"
#include "../app/dv_set.c"

static void text(char *to, const char *s)
{
    int i = 0;

    for (; s[i] && i < CALL_TEXT_MAX; i++)
        to[i] = s[i];
    to[i] = 0;
}

static struct call_entry entry(int mode, const char *src, uint32_t id, int tag)
{
    struct call_entry e;

    memset(&e, 0, sizeof e);
    e.mode = (uint8_t)mode;
    text(e.text[CALL_T_SRC], src);
    if (id) {
        e.have_ids = 1;
        e.src = id;
    }
    e.at_s = (uint32_t)tag;
    return e;
}

static void test_to_me(void)
{
    CHECK_EQ(dv_to_me("N0CALL", "N0CALL"), 1);
    CHECK_EQ(dv_to_me("N0CALL  ", "N0CALL"), 1);        /* the field's trailing spaces */
    CHECK_EQ(dv_to_me("n0call", "N0CALL"), 1);          /* case */
    CHECK_EQ(dv_to_me("N0CALL", "N0CALL/P"), 1);        /* the note after '/' */
    CHECK_EQ(dv_to_me("N0CALL", "VE3/N0CALL"), 1);      /* a prefix */
    CHECK_EQ(dv_to_me("VE3", "VE3/N0CALL"), 1);
    CHECK_EQ(dv_to_me("N0CALL/P", "N0CALL/P"), 1);
    CHECK_EQ(dv_to_me("N0CAL", "N0CALL"), 0);
    CHECK_EQ(dv_to_me("N0CALLX", "N0CALL"), 0);
    CHECK_EQ(dv_to_me("N0CALL B", "N0CALL"), 0);        /* a repeater's module: not us */
    CHECK_EQ(dv_to_me("CQCQCQ", "N0CALL"), 0);
    CHECK_EQ(dv_to_me("W1AW", "N0CALL"), 0);
    CHECK_EQ(dv_to_me("", "N0CALL"), 0);
    CHECK_EQ(dv_to_me("        ", "N0CALL"), 0);
    CHECK_EQ(dv_to_me("N0CALL", ""), 0);
    CHECK_EQ(dv_to_me("", ""), 0);
    CHECK_EQ(dv_to_me(0, "N0CALL"), 0);
    CHECK_EQ(dv_to_me("N0CALL", 0), 0);
    CHECK_EQ(dv_to_me("N0CALL", "/"), 0);
    CHECK_EQ(dv_to_me("N0CALLN0CALL", "N0CALLN0CALL"), 0);     /* longer than a field */
    CHECK_EQ(dv_to_me("N0CALL", "N0CALL/"), 1);
}

static void test_sql(void)
{
    CHECK_EQ(dv_sql_open(DV_DSQL_OFF, "CQCQCQ", "N0CALL", 0), 1);
    CHECK_EQ(dv_sql_open(DV_DSQL_OFF, "", "", 0), 1);
    CHECK_EQ(dv_sql_open(DV_DSQL_CSQL, "CQCQCQ", "N0CALL", 0), 0);
    CHECK_EQ(dv_sql_open(DV_DSQL_CSQL, "N0CALL  ", "N0CALL", 0), 1);
    CHECK_EQ(dv_sql_open(DV_DSQL_CSQL, "CQCQCQ", "N0CALL", DV_FLAG_BK), 1);
    CHECK_EQ(dv_sql_open(DV_DSQL_CSQL, "CQCQCQ", "N0CALL", DV_FLAG_EMR | 0x40), 1);
    CHECK_EQ(dv_sql_open(DV_DSQL_CSQL, "CQCQCQ", "N0CALL", 0x40 | 0x07), 0);   /* other flags */
    CHECK_EQ(dv_sql_open(DV_DSQL_CSQL, "CQCQCQ", "", 0), 0);   /* no call set: shut */
    CHECK_EQ(dv_sql_open(99, "CQCQCQ", "N0CALL", 0), 1);       /* unknown: as OFF */
    CHECK_EQ(dv_sql_open(-1, "CQCQCQ", "N0CALL", 0), 1);
}

static void test_caller(void)
{
    struct call_entry a = entry(CALL_DSTAR, "N0CALL", 0, 1), b = entry(CALL_DSTAR, "n0call  ", 0, 2),
                      c = entry(CALL_YSF, "N0CALL", 0, 3), d = entry(CALL_DMR, "", 3100001, 4),
                      e = entry(CALL_DMR, "", 3100001, 5), f = entry(CALL_DMR, "", 3100002, 6),
                      g = entry(CALL_DSTAR, "", 0, 7), h = entry(CALL_DMR, "", 0, 8);

    CHECK_EQ(dv_same_caller(&a, &b), 1);
    CHECK_EQ(dv_same_caller(&a, &c), 0);        /* another mode */
    CHECK_EQ(dv_same_caller(&d, &e), 1);
    CHECK_EQ(dv_same_caller(&d, &f), 0);
    CHECK_EQ(dv_same_caller(&g, &g), 0);        /* nothing to tell by */
    CHECK_EQ(dv_same_caller(&h, &h), 0);
    CHECK_EQ(dv_same_caller(&a, 0), 0);
}

static void test_latest(void)
{
    static struct call_entry l[CALL_LOG_N];
    struct call_entry n0 = entry(CALL_DSTAR, "N0CALL", 0, 0), w = entry(CALL_DSTAR, "W1AW", 0, 0);
    int n;

    l[0] = entry(CALL_DSTAR, "N0CALL", 0, 10);
    l[1] = entry(CALL_DSTAR, "W1AW", 0, 11);
    l[2] = entry(CALL_DSTAR, "N0CALL", 0, 12);
    l[3] = entry(CALL_DMR, "", 3100001, 13);
    l[4] = entry(CALL_YSF, "N0CALL", 0, 14);
    n = dv_keep_latest(l, 5, &n0);
    CHECK_EQ(n, 3);
    CHECK_EQ(l[0].at_s, 11);            /* the others, in order */
    CHECK_EQ(l[1].at_s, 13);
    CHECK_EQ(l[2].at_s, 14);
    n = dv_keep_latest(l, n, &w);
    CHECK_EQ(n, 2);
    CHECK_EQ(l[0].at_s, 13);
    CHECK_EQ(dv_keep_latest(l, 0, &w), 0);
    CHECK_EQ(dv_keep_latest(l, -3, &w), 0);
    CHECK_EQ(dv_keep_latest(0, 5, &w), 0);
    /* a count past the list: no further than its end */
    for (int i = 0; i < CALL_LOG_N; i++)
        l[i] = entry(CALL_DSTAR, "W1AW", 0, i);
    CHECK_EQ(dv_keep_latest(l, CALL_LOG_N + 50, &w), 0);
}

static void test_cfg(void)
{
    char my[16];
    int dsql = -1;

    dv_set_read(&dsql, my);
    CHECK_EQ(dsql, DV_DSQL_OFF);
    CHECK_STR(my, "");
    dv_set_apply(DV_DSQL_CSQL, "N0CALL/P");
    dv_set_read(&dsql, my);
    CHECK_EQ(dsql, DV_DSQL_CSQL);
    CHECK_STR(my, "N0CALL/P");
    CHECK_EQ(dv_rx_cfg.seq & 1, 0);
    dv_set_apply(7, "ABCDEFGHIJKLMNOPQRSTUVWXYZ");      /* bad value, too long */
    dv_set_read(&dsql, my);
    CHECK_EQ(dsql, DV_DSQL_OFF);
    CHECK_STR(my, "ABCDEFGHIJKLMNO");
    dv_set_apply(DV_DSQL_OFF, 0);
    dv_set_read(&dsql, my);
    CHECK_STR(my, "");
    dv_rx_cfg.seq++;                    /* a change never finished: as OFF */
    dv_set_read(&dsql, my);
    CHECK_EQ(dsql, DV_DSQL_OFF);
    dv_rx_cfg.seq++;
}

static void test_reply(void)
{
    struct call_entry a = entry(CALL_DSTAR, "W1AW", 0, 1), b = a, c = entry(CALL_YSF, "W1AW", 0, 2);

    text(a.text[CALL_T_DST], "N0CALL  ");
    text(b.text[CALL_T_DST], "CQCQCQ");
    text(c.text[CALL_T_DST], "N0CALL");
    CHECK_EQ(dv_reply_due(&a, "N0CALL"), 1);
    CHECK_EQ(dv_reply_due(&a, "N0CALL/P"), 1);
    CHECK_EQ(dv_reply_due(&a, "W1AW"), 0);
    CHECK_EQ(dv_reply_due(&b, "N0CALL"), 0);
    CHECK_EQ(dv_reply_due(&c, "N0CALL"), 0);    /* D-STAR's only */
    CHECK_EQ(dv_reply_due(&a, ""), 0);
    CHECK_EQ(dv_reply_due(0, "N0CALL"), 0);
}

static void test_rpt(void)
{
    CHECK_EQ(dv_rpt_input(145250000u, 0), 144650000u);
    CHECK_EQ(dv_rpt_input(145250000u, 1), 145850000u);
    CHECK_EQ(dv_rpt_input(439500000u, 4), 434500000u);
    CHECK_EQ(dv_rpt_input(439500000u, 5), 444500000u);
    CHECK_EQ(dv_rpt_input(1293000000u, 2), 1291400000u);
    CHECK_EQ(dv_rpt_input(145250000u, 99), 144650000u);         /* out of range: the first */
    CHECK_EQ(dv_rpt_input(145250000u, -1), 144650000u);
    CHECK_EQ(dv_rpt_input(500000u, 0), 0u);                     /* below 0 Hz */
    CHECK_EQ(dv_rpt_input(600000u, 0), 0u);                     /* 0 Hz */
    CHECK_EQ(dv_rpt_input(0, 1), 0u);
    CHECK_EQ(dv_rpt_input(3999500000u, 5), 0u);                 /* past 4 GHz */
}

int main(void)
{
    test_rpt();
    test_reply();
    test_to_me();
    test_sql();
    test_caller();
    test_latest();
    test_cfg();
    return check_done("test_dv_set");
}
