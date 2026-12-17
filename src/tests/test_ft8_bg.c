/* ft8_bg.c: when FT8 in background decodes, and the work area handed to
 * WSPR and back */
#include "host.h"
#include "../app/ft8_slot.c"
#include "../app/ft8_view.c"
#include "../ui/lanes.c"
#include "../app/ft8_bg.c"

/* ON, the page closed, USB on 20 m's FT8 dial, the area free */
static struct ft8_bg_in base(void)
{
    struct ft8_bg_in in = { 0 };

    in.setting = 1;
    in.usb = 1;
    in.dial_hz = 14074000;
    in.owner = SBX_RXMODE_NONE;
    return in;
}

static void test_mode(void)
{
    struct ft8_bg_in in = base();

    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_FT8);
    in.setting = 0;                     /* OFF, the default */
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_OFF);

    in = base();
    in.page = 1;                        /* the page runs it itself */
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_OFF);

    in = base();
    in.usb = 0;                         /* LSB, CW, FM ...: not */
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_OFF);

    /* every FT8 dial of TUNE's, and every FT4 one as FT4 */
    {
        int n;
        const uint32_t *t = ft8_dials(0, &n);

        for (int i = 0; i < n; i++) {
            in = base();
            in.dial_hz = t[i];
            CHECK_EQ(ft8_bg_mode(&in), FT8_BG_FT8);
        }
        t = ft8_dials(1, &n);
        for (int i = 0; i < n; i++) {
            in = base();
            in.dial_hz = t[i];
            CHECK_EQ(ft8_bg_mode(&in), FT8_BG_FT4);
        }
    }

    /* tuned away, even by 10 Hz: not */
    in = base();
    in.dial_hz = 14074010;
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_OFF);
    in.dial_hz = 14250000;
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_OFF);
    in.dial_hz = 0;
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_OFF);

    in = base();
    in.sql_shut = 1;                    /* the squelch shut: nothing to decode */
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_OFF);

    /* the work area: ours (FT8 or FT4) goes on; WSPR's, or WSPR asking: not */
    in = base();
    in.owner = SBX_RXMODE_FT8;
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_FT8);
    in.owner = SBX_RXMODE_FT4;
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_FT8);
    in.owner = SBX_RXMODE_WSPR;
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_OFF);
    in.owner = SBX_RXMODE_DETECT;      /* the scope's mode labels: they give way */
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_FT8);
    in.dial_hz = 14080000;              /* ... on an FT4 dial too */
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_FT4);
    in.dial_hz = 14074000;
    in.owner = 7;                       /* a user added later */
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_OFF);
    in = base();
    in.other_on = 1;
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_OFF);
    in.owner = SBX_RXMODE_FT8;         /* still ours: let go */
    CHECK_EQ(ft8_bg_mode(&in), FT8_BG_OFF);
}

static void test_want(void)
{
    int ft4 = -1;

    /* the page open: its own mode, whatever the background's */
    CHECK_EQ(ft8_bg_want(1, 0, FT8_BG_OFF, &ft4), 1);
    CHECK_EQ(ft4, 0);
    CHECK_EQ(ft8_bg_want(1, 1, FT8_BG_FT8, &ft4), 1);
    CHECK_EQ(ft4, 1);
    CHECK_EQ(ft8_bg_want(1, 0, FT8_BG_FT4, &ft4), 1);
    CHECK_EQ(ft4, 0);
    /* closed: the background's, the mode its dial's */
    CHECK_EQ(ft8_bg_want(0, 1, FT8_BG_FT8, &ft4), 1);
    CHECK_EQ(ft4, 0);
    CHECK_EQ(ft8_bg_want(0, 0, FT8_BG_FT4, &ft4), 1);
    CHECK_EQ(ft4, 1);
    CHECK_EQ(ft8_bg_want(0, 1, FT8_BG_OFF, &ft4), 0);
    CHECK_EQ(ft8_bg_want(0, 0, FT8_BG_OFF, &ft4), 0);
}

static void test_sql(void)
{
    struct ft8_bg_sql s = { 0 };

    CHECK_EQ(ft8_bg_sql(&s, 1, 1000), 0);
    CHECK_EQ(ft8_bg_sql(&s, 0, 2000), 0);      /* closed: not shut yet */
    CHECK_EQ(ft8_bg_sql(&s, 0, 2000 + FT8_BG_SQL_MS - 1), 0);
    CHECK_EQ(ft8_bg_sql(&s, 0, 2000 + FT8_BG_SQL_MS), 1);
    CHECK_EQ(ft8_bg_sql(&s, 0, 60000), 1);
    CHECK_EQ(ft8_bg_sql(&s, 1, 60001), 0);     /* open again: at once */
    CHECK_EQ(ft8_bg_sql(&s, 0, 60002), 0);     /* the time counted again */
    CHECK_EQ(ft8_bg_sql(&s, 1, 60003), 0);
    /* the clock wrapping */
    CHECK_EQ(ft8_bg_sql(&s, 0, 0xFFFFFF00u), 0);
    CHECK_EQ(ft8_bg_sql(&s, 0, 0xFFFFFF00u + FT8_BG_SQL_MS), 1);
}

/* ---- the hand-over: the two tasks' rounds as ft8_rx.c and wspr_rx.c run
 * them (each claims from its own task, lets go when off), the area as
 * shackbox_rxmode.h's */

static int area, releases;

static int claim(int mode)
{
    if (area != SBX_RXMODE_NONE && area != mode)
        return SBX_RXMODE_BUSY;
    area = mode;
    return 0;
}

static int release(int mode)
{
    if (area != mode)
        return SBX_RXMODE_BUSY;
    area = SBX_RXMODE_NONE;
    releases++;
    return 0;
}

struct sim {
    struct ft8_bg_in in;                /* setting, page, usb, dial; the rest from the sim */
    int page_ft4;
    int ft8_on, ft8_ft4, ft8_held;      /* the ft8 task's own */
    int wspr_want, wspr_held;           /* WSPR's page open; its task's */
};

static void ft8_round(struct sim *m)
{
    int ft4, bg, on;

    m->in.other_on = m->wspr_want;
    m->in.owner = area;
    bg = ft8_bg_mode(&m->in);
    on = ft8_bg_want(m->in.page, m->page_ft4, bg, &ft4);
    if (on != m->ft8_on || (m->ft8_held && ft4 != m->ft8_ft4)) {
        m->ft8_on = on;
        if (m->ft8_held) {
            CHECK_EQ(release(m->ft8_ft4 ? SBX_RXMODE_FT4 : SBX_RXMODE_FT8), 0);
            m->ft8_held = 0;
        }
    }
    if (m->ft8_on && !m->ft8_held && !claim(ft4 ? SBX_RXMODE_FT4 : SBX_RXMODE_FT8)) {
        m->ft8_held = 1;
        m->ft8_ft4 = ft4;
    }
}

static void wspr_round(struct sim *m)
{
    if (!m->wspr_want && m->wspr_held) {
        CHECK_EQ(release(SBX_RXMODE_WSPR), 0);
        m->wspr_held = 0;
    }
    if (m->wspr_want && !m->wspr_held && !claim(SBX_RXMODE_WSPR))
        m->wspr_held = 1;
}

/* a few rounds of both, in either order */
static void rounds(struct sim *m, int n)
{
    for (int i = 0; i < n; i++) {
        if (i & 1) {
            wspr_round(m);
            ft8_round(m);
        } else {
            ft8_round(m);
            wspr_round(m);
        }
    }
}

static void test_wspr_handover(void)
{
    struct sim m = { 0 };

    area = SBX_RXMODE_NONE;
    m.in = base();
    rounds(&m, 3);                      /* background FT8 decoding */
    CHECK(m.ft8_on && m.ft8_held);
    CHECK_EQ(area, SBX_RXMODE_FT8);

    m.wspr_want = 1;                    /* WSPR's page opened: FT8 gives way */
    rounds(&m, 3);
    CHECK(!m.ft8_on && !m.ft8_held);
    CHECK(m.wspr_held);
    CHECK_EQ(area, SBX_RXMODE_WSPR);
    rounds(&m, 10);                     /* and stays off */
    CHECK_EQ(area, SBX_RXMODE_WSPR);
    CHECK(!m.ft8_on);

    m.wspr_want = 0;                    /* closed: FT8 on again */
    rounds(&m, 3);
    CHECK(!m.wspr_held);
    CHECK(m.ft8_on && m.ft8_held);
    CHECK_EQ(area, SBX_RXMODE_FT8);

    /* WSPR's task slow letting go (a decode finishing): FT8 waits for it */
    m.wspr_want = 1;
    rounds(&m, 2);
    CHECK_EQ(area, SBX_RXMODE_WSPR);
    m.wspr_want = 0;
    ft8_round(&m);                      /* WSPR still holds it: not claimed */
    CHECK(!m.ft8_held);
    CHECK_EQ(area, SBX_RXMODE_WSPR);
    wspr_round(&m);
    ft8_round(&m);
    CHECK(m.ft8_held);
    CHECK_EQ(area, SBX_RXMODE_FT8);

    /* FT4's dial: the area handed from FT8 to FT4 in the one task */
    m.in.dial_hz = 14080000;
    rounds(&m, 2);
    CHECK(m.ft8_on && m.ft8_held && m.ft8_ft4);
    CHECK_EQ(area, SBX_RXMODE_FT4);
    m.wspr_want = 1;                    /* and to WSPR from FT4 */
    rounds(&m, 3);
    CHECK_EQ(area, SBX_RXMODE_WSPR);
    m.wspr_want = 0;
    rounds(&m, 3);
    CHECK_EQ(area, SBX_RXMODE_FT4);

    /* tuned away: let go; back: again */
    m.in.dial_hz = 14200000;
    rounds(&m, 2);
    CHECK(!m.ft8_on && !m.ft8_held);
    CHECK_EQ(area, SBX_RXMODE_NONE);
    m.in.dial_hz = 14074000;
    rounds(&m, 2);
    CHECK(m.ft8_on && !m.ft8_ft4);
    CHECK_EQ(area, SBX_RXMODE_FT8);
    m.in.usb = 0;                       /* the mode changed */
    rounds(&m, 2);
    CHECK_EQ(area, SBX_RXMODE_NONE);
    m.in.usb = 1;
    rounds(&m, 2);
    CHECK_EQ(area, SBX_RXMODE_FT8);

    /* the page opened over background FT8: the same receiver goes on,
     * not let go and claimed again */
    {
        int was = releases;

        m.in.page = 1;
        ft8_round(&m);
        CHECK_EQ(releases, was);
    }
    CHECK(m.ft8_on && m.ft8_held);
    CHECK_EQ(area, SBX_RXMODE_FT8);
    /* the page's WSPR rule as before: WSPR asking does not stop the page */
    m.wspr_want = 1;
    rounds(&m, 3);
    CHECK(m.ft8_held);
    CHECK(!m.wspr_held);
    CHECK_EQ(area, SBX_RXMODE_FT8);
    m.wspr_want = 0;
    /* closed again: background on, the receiver kept */
    {
        int was = releases;

        m.in.page = 0;
        rounds(&m, 2);
        CHECK_EQ(releases, was);
    }
    CHECK(m.ft8_on && m.ft8_held);
    CHECK_EQ(area, SBX_RXMODE_FT8);

    /* the setting OFF: let go */
    m.in.setting = 0;
    rounds(&m, 2);
    CHECK(!m.ft8_on);
    CHECK_EQ(area, SBX_RXMODE_NONE);
}

/* Scout (scout_run.h) asking: after the page, before background; FT8 only */
static void test_scout(void)
{
    int ft4 = -1;

    CHECK_EQ(ft8_bg_want_scout(0, 1, 1, FT8_BG_OFF, &ft4), 1);     /* the page's FT4 key kept: FT8 */
    CHECK_EQ(ft4, 0);
    CHECK_EQ(ft8_bg_want_scout(0, 0, 1, FT8_BG_FT4, &ft4), 1);     /* background on an FT4 dial: Scout's FT8 */
    CHECK_EQ(ft4, 0);
    CHECK_EQ(ft8_bg_want_scout(1, 1, 1, FT8_BG_OFF, &ft4), 1);     /* the page first, in its mode */
    CHECK_EQ(ft4, 1);
    CHECK_EQ(ft8_bg_want_scout(0, 0, 0, FT8_BG_OFF, &ft4), 0);     /* no Scout: as before */
    CHECK_EQ(ft8_bg_want_scout(0, 0, 0, FT8_BG_FT4, &ft4), 1);
    CHECK_EQ(ft4, 1);
    /* background off while Scout runs: ft8_rx.c gives it page 1 */
    {
        struct ft8_bg_in in = base();

        in.page = 1;
        CHECK_EQ(ft8_bg_mode(&in), FT8_BG_OFF);
    }
}

int main(void)
{
    test_scout();
    test_mode();
    test_want();
    test_sql();
    test_wspr_handover();
    return check_done("test_ft8_bg");
}
