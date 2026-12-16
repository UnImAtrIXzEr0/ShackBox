/* bbs_mon.c: the BBS's call, TNC2 lines taken apart, the monitor's lines
 * and connect requests (retries counted once), the band lock in words */
#include "host.h"
#include "lib.h"
#include "../app/bbs_mon.c"

static struct bbs_mon mon;

static int frame(const char *t, const char *call, int answer, uint32_t now)
{
    return bbs_mon_frame(&mon, t, (int)strlen(t), call, answer, now, 754);
}

static void test_call(void)
{
    char c[BBS_CALL];

    CHECK_EQ(bbs_call_make("n0call", 1, c), 0);
    CHECK_STR(c, "N0CALL-1");
    CHECK_EQ(bbs_call_make("W1AW", 0, c), 0);
    CHECK_STR(c, "W1AW");
    CHECK_EQ(bbs_call_make("W1AW-9", 15, c), 0);      /* My Call's own SSID: ours instead */
    CHECK_STR(c, "W1AW-15");
    CHECK_EQ(bbs_call_make("W1AW", 16, c), 0);        /* out of range: none */
    CHECK_STR(c, "W1AW");
    CHECK_EQ(bbs_call_make("", 1, c), -1);
    CHECK_STR(c, "");
    CHECK_EQ(bbs_call_make(0, 1, c), -1);
    CHECK_EQ(bbs_call_make("W1AW/P", 1, c), -2);
    CHECK_STR(c, "");
    CHECK_EQ(bbs_call_make("N0CALLX", 1, c), -2);     /* 7 characters */
    CHECK_EQ(bbs_call_make("-1", 1, c), -2);          /* no base */
    CHECK(bbs_call_same("N0CALL-1", 8, "n0call-1"));
    CHECK(bbs_call_same("N0CALL", 6, "N0CALL-0"));
    CHECK(bbs_call_same("N0CALL-0", 8, "N0CALL"));
    CHECK(!bbs_call_same("N0CALL-1", 8, "N0CALL"));
    CHECK(!bbs_call_same("N0CALL-1", 8, "N0CALL-11"));
    CHECK(!bbs_call_same("N0CAL", 5, "N0CALL"));
    CHECK(!bbs_call_same("N0CALL-16", 9, "N0CALL-16"));  /* not an SSID */
    CHECK(!bbs_call_same("N0CALL-", 7, "N0CALL"));
    CHECK(!bbs_call_same("", 0, ""));
    CHECK(!bbs_call_same("-1", 2, "-1"));
    CHECK(bbs_call_same("N0CALL-1xyz", 8, "N0CALL-1"));  /* the length rules */
}

static void test_split(void)
{
    struct bbs_tnc2 f;

    CHECK_EQ(bbs_tnc2_split("W1AW-7>N0CALL-1:", 16, &f), 0);
    CHECK_STR(f.src, "W1AW-7");
    CHECK_STR(f.dst, "N0CALL-1");
    CHECK_EQ(f.info_len, 0);
    CHECK_EQ(bbs_tnc2_split("W1AW>APRS,WIDE1-1*,WIDE2-1:!4903.50N/07201.75W-", 47, &f), 0);
    CHECK_STR(f.dst, "APRS");
    CHECK_EQ(f.info_len, 20);
    CHECK_EQ(bbs_tnc2_split("W1AW>APRS:a:b", 13, &f), 0);   /* the first ':' after '>' */
    CHECK_EQ(f.info_len, 3);
    CHECK_EQ(bbs_tnc2_split("W1AW APRS:x", 11, &f), -1);    /* no '>' */
    CHECK_EQ(bbs_tnc2_split("W1AW>APRS", 9, &f), -1);       /* no ':' */
    CHECK_EQ(bbs_tnc2_split(">APRS:x", 7, &f), -1);         /* no sender */
    CHECK_EQ(bbs_tnc2_split("W1AW>:x", 7, &f), -1);         /* no destination */
    CHECK_EQ(bbs_tnc2_split("W1AW>,X:x", 9, &f), -1);
    CHECK_EQ(bbs_tnc2_split("ABCDEFGHIJ>APRS:x", 17, &f), -1);  /* too long */
    CHECK_EQ(bbs_tnc2_split("W1\x01W>APRS:x", 11, &f), -1); /* a control byte */
    CHECK_STR(f.src, "");
    CHECK_EQ(bbs_tnc2_split("W1AW>APRS:x", 0, &f), -1);
    CHECK_EQ(bbs_tnc2_split(0, 5, &f), -1);
    CHECK_EQ(bbs_tnc2_split("W1AW>APRS:x", 5, &f), -1);     /* the length rules */
}

static void test_monitor(void)
{
    char big[300];

    bbs_mon_init(&mon);
    CHECK_EQ(frame("W1AW>APRS:hello", "N0CALL-1", 1, 10), 0);
    CHECK_EQ(mon.n_heard, 1);
    CHECK_STR(mon.heard[0].line, "W1AW>APRS:hello");
    CHECK_EQ(mon.heard[0].to_us, 0);
    CHECK_EQ(mon.heard[0].utc_min, 754);
    /* a connect request, its retries one; the BBS call's -0 the same */
    CHECK_EQ(frame("W1AW-7>N0CALL-1:", "N0CALL-1", 1, 20), 1);
    CHECK_EQ(mon.n_tries, 1);
    CHECK_STR(mon.tries[0].from, "W1AW-7");
    CHECK_EQ(mon.tries[0].count, 1);
    CHECK_EQ(mon.tries[0].answer, 1);
    CHECK_EQ(mon.heard[0].to_us, 1);
    CHECK_EQ(frame("w1aw-7>n0call-1,WIDE1-1*:", "N0CALL-1", 0, 24), 1);
    CHECK_EQ(mon.n_tries, 1);
    CHECK_EQ(mon.tries[0].count, 2);
    CHECK_EQ(mon.tries[0].first_s, 20u);
    CHECK_EQ(mon.tries[0].last_s, 24u);
    CHECK_EQ(mon.tries[0].answer, 0);   /* the band lock as it is now */
    CHECK_EQ(mon.requests, 1u);
    /* not requests: information, another SSID, from ourselves, no call set */
    CHECK_EQ(frame("W1AW-7>N0CALL-1::hello", "N0CALL-1", 1, 25), 0);
    CHECK_EQ(mon.heard[0].to_us, 1);
    CHECK_EQ(frame("W1AW-7>N0CALL:", "N0CALL-1", 1, 26), 0);
    CHECK_EQ(frame("N0CALL-1>N0CALL-1:", "N0CALL-1", 1, 27), 0);
    CHECK_EQ(frame("W1AW-7>N0CALL-1:", "", 1, 28), 0);
    CHECK_EQ(frame("W1AW-7>N0CALL-1:", 0, 1, 28), 0);
    CHECK_EQ(mon.n_tries, 1);
    /* another caller: on top; the first again later than the gap: a new one */
    CHECK_EQ(frame("N0CALL-3>N0CALL-1:", "N0CALL-1", 1, 30), 1);
    CHECK_STR(mon.tries[0].from, "N0CALL-3");
    CHECK_EQ(frame("W1AW-7>N0CALL-1:", "N0CALL-1", 1, 24 + BBS_TRY_GAP_S + 1), 1);
    CHECK_EQ(mon.n_tries, 3);
    CHECK_EQ(mon.tries[0].count, 1);
    CHECK_EQ(mon.requests, 3u);
    /* the first caller again within the gap: moved to the top */
    CHECK_EQ(frame("N0CALL-3>N0CALL-1:", "N0CALL-1", 1, 31), 1);
    CHECK_STR(mon.tries[0].from, "N0CALL-3");
    CHECK_EQ(mon.tries[0].count, 2);
    CHECK_STR(mon.tries[1].from, "W1AW-7");
    CHECK_EQ(mon.n_tries, 3);
    /* the lists stay in their size, newest first */
    for (int i = 0; i < BBS_TRIES + 5; i++) {
        char t[32];

        format(t, sizeof t, "W1AW-%d>N0CALL-1:", i % 16);
        frame(t, "N0CALL-1", 1, 1000 + 1000 * (uint32_t)i);
    }
    CHECK_EQ(mon.n_tries, BBS_TRIES);
    CHECK_EQ(mon.n_heard, BBS_HEARD);
    CHECK_STR(mon.tries[0].from, "W1AW-0");             /* i = 16: the last */
    CHECK_EQ(mon.frames, 11u + BBS_TRIES + 5);
    /* any bytes: a long line cut, control bytes a '.' */
    for (int i = 0; i < (int)sizeof big; i++)
        big[i] = (char)(i % 7 ? 'a' + i % 26 : i % 2 ? 0x01 : 0xFF);
    CHECK_EQ(bbs_mon_frame(&mon, big, sizeof big, "N0CALL-1", 1, 5, -5), 0);
    CHECK_EQ(strlen(mon.heard[0].line), (unsigned)BBS_LINE);
    CHECK_EQ(mon.heard[0].line[0], '.');
    CHECK_EQ(mon.heard[0].utc_min, -1);
    CHECK_EQ(bbs_mon_frame(&mon, big, 0, "N0CALL-1", 1, 5, 2000), 0);
    CHECK_STR(mon.heard[0].line, "");
    CHECK_EQ(mon.heard[0].utc_min, -1);
    CHECK_EQ(bbs_mon_frame(&mon, 0, 5, "N0CALL-1", 1, 5, 0), 0);
    CHECK_EQ(bbs_mon_frame(&mon, big, -1, "N0CALL-1", 1, 5, 0), 0);
    /* counts out of range (a copy gone wrong) are brought back */
    mon.n_heard = 1000;
    mon.n_tries = 1000;
    frame("W1AW-7>N0CALL-1:", "N0CALL-1", 1, 1000000);
    CHECK_EQ(mon.n_heard, BBS_HEARD);
    CHECK_EQ(mon.n_tries, BBS_TRIES);
}

static void test_band(void)
{
    char t[6];

    /* the library's default list (policy.rs DEFAULT_ALLOWED), edges in */
    static const uint32_t in[] = { 50100000, 54000000, 52525000, 144100000, 144390000, 146520000,
                                   148000000, 222000000, 223500000, 225000000, 430000000,
                                   446000000, 450000000, 902000000, 928000000 };
    static const uint32_t out[] = { 0, 1, 7074000, 14105000, 28120000, 50099999, 54000001,
                                    144000000, 144099999, 148000001, 221999999, 225000001,
                                    429999999, 450000001, 901999999, 928000001, 1240000000,
                                    0xFFFFFFFFu };

    for (unsigned i = 0; i < sizeof in / sizeof in[0]; i++)
        CHECK_EQ(bbs_band_allowed(in[i]), 1);
    for (unsigned i = 0; i < sizeof out / sizeof out[0]; i++)
        CHECK_EQ(bbs_band_allowed(out[i]), 0);
    CHECK_EQ(bbs_band_reason(146520000, 1), BBS_BAND_OK);
    CHECK_EQ(bbs_band_reason(0, 0), BBS_BAND_UNKNOWN);
    CHECK_EQ(bbs_band_reason(0, 1), BBS_BAND_UNKNOWN);  /* unknown is never allowed */
    CHECK_EQ(bbs_band_reason(7074000, 0), BBS_BAND_HF);
    CHECK_EQ(bbs_band_reason(144050000, 0), BBS_BAND_OUTSIDE);
    CHECK_EQ(bbs_band_reason(49999999, 0), BBS_BAND_HF);
    CHECK_EQ(bbs_band_reason(50000000, 0), BBS_BAND_OUTSIDE);
    CHECK_STR(bbs_band_text(BBS_BAND_OK), "allowed for unattended operation");
    CHECK(bbs_band_text(BBS_BAND_HF)[0] == 'n');
    CHECK(bbs_band_text(99)[0] == 'n');
    bbs_utc_text(t, 754);
    CHECK_STR(t, "12:34");
    bbs_utc_text(t, 0);
    CHECK_STR(t, "00:00");
    bbs_utc_text(t, 1439);
    CHECK_STR(t, "23:59");
    bbs_utc_text(t, -1);
    CHECK_STR(t, "");
    bbs_utc_text(t, 1440);
    CHECK_STR(t, "");
}

int main(void)
{
    test_call();
    test_split();
    test_monitor();
    test_band();
    return check_done("test_bbs_mon");
}
