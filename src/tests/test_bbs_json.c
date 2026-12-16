/* bbs_json.c: escaping (quotes, backslashes, control bytes, 8-bit bytes),
 * a buffer too small never giving half an object, the biggest copy
 * fitting BBS_JSON_MAX, and the text read back by lib/json.c */
#include "host.h"
#include "lib.h"
#include "json.h"
#include "../app/bbs_mon.c"
#include "../app/bbs_json.c"

static struct bbs_snap snap;
static char out[BBS_JSON_MAX + 64], copy[BBS_JSON_MAX + 64];
static struct json pool[1024];

static void fill(char *d, int n, char c)  /* n - 1 of c and a NUL */
{
    memset(d, c, (unsigned)(n - 1));
    d[n - 1] = 0;
}

static const struct json *parse(const char *text)
{
    struct json_error err;
    const struct json *j;

    memcpy(copy, text, strlen(text) + 1);
    j = json_parse(copy, pool, sizeof pool / sizeof pool[0], &err);
    if (!j)
        host_say_str(__FILE__, err.line, "json_parse", err.what, "");
    return j;
}

/* every size short of the whole: -1 and "" */
static void check_short(int (*fn)(const void *, char *, int), const void *x, int whole)
{
    int bad = 0;

    for (int size = 0; size <= whole; size++) {
        memset(out, 'X', sizeof out);
        if (fn(x, out, size) != -1 || (size > 0 && out[0] != 0))
            bad++;
    }
    CHECK_EQ(bad, 0);
    CHECK_EQ(fn(x, out, whole + 1), whole);
}

static int snap_fn(const void *x, char *o, int size)
{
    return bbs_json_snap(x, o, size);
}

static int msg_fn(const void *x, char *o, int size)
{
    return bbs_json_msg(x, o, size);
}

static void test_writer(void)
{
    struct bbs_jw w;
    char t[64];

    bbs_jw_init(&w, t, sizeof t);
    bbs_jw_str(&w, "a\"b\\c\r\n\t\x01\x1f\x7f\xff/", -1);
    CHECK_EQ(bbs_jw_end(&w), (int)strlen(t));
    CHECK_STR(t, "\"a\\\"b\\\\c\\r\\n\\t\\u0001\\u001f\\u007f\\u00ff/\"");
    bbs_jw_init(&w, t, sizeof t);
    bbs_jw_str(&w, "abcdef", 3);
    bbs_jw_num(&w, -12);
    bbs_jw_str(&w, 0, -1);
    CHECK_EQ(bbs_jw_end(&w), 10);
    CHECK_STR(t, "\"abc\"-12\"\"");
    /* too small: nothing, however far it got */
    bbs_jw_init(&w, t, 5);
    bbs_jw_str(&w, "abcdef", -1);
    bbs_jw_raw(&w, "x");
    CHECK_EQ(bbs_jw_end(&w), -1);
    CHECK_STR(t, "");
    bbs_jw_init(&w, t, 3);              /* an escape that would not fit whole */
    bbs_jw_str(&w, "\x01", -1);
    CHECK_EQ(bbs_jw_end(&w), -1);
    CHECK_STR(t, "");
    bbs_jw_init(&w, 0, 10);
    bbs_jw_raw(&w, "x");
    CHECK_EQ(bbs_jw_end(&w), -1);
    bbs_jw_init(&w, t, 0);
    CHECK_EQ(bbs_jw_end(&w), -1);
}

static void test_snap(void)
{
    const struct json *j, *e;
    int n;

    memset(&snap, 0, sizeof snap);
    n = bbs_json_snap(&snap, out, sizeof out);
    CHECK(n > 0);
    CHECK((j = parse(out)) != 0);
    CHECK_EQ(json_int(json_get(j, "started"), 0), 1);
    CHECK_STR(json_str(json_get(j, "tx"), ""), "locked");
    CHECK_EQ(json_count(json_get(j, "heard")), 0);
    CHECK_STR(json_str(json_get(j, "card"), ""), "reading");
    /* some of everything */
    snap.now_s = 100;
    memcpy(snap.call, "N0CALL-1", 9);
    snap.listening = 1;
    snap.hz = 146520000;
    snap.allowed = 1;
    snap.band = BBS_BAND_OK;
    bbs_mon_frame(&snap.mon, "W1AW>APRS:say \"hi\" \\o/", 22, snap.call, 1, 90, 754);
    bbs_mon_frame(&snap.mon, "W1AW-7>N0CALL-1:", 16, snap.call, 1, 95, -1);
    snap.card = BBS_CARD_OK;
    snap.n_msgs = 2;
    snap.head[0] = (struct bbs_head){ 3, 1, "W1AW", "N0CALL", "old" };
    snap.head[1] = (struct bbs_head){ 7, 0, "W1AW", "N0CALL", "new \"one\"" };
    n = bbs_json_snap(&snap, out, sizeof out);
    CHECK(n > 0);
    CHECK((j = parse(out)) != 0);
    CHECK_STR(json_str(json_get(j, "call"), ""), "N0CALL-1");
    CHECK_EQ(json_int(json_get(j, "hz"), 0), 146520000);
    CHECK_EQ(json_int(json_get(j, "allowed"), 0), 1);
    CHECK_STR(json_str(json_get(j, "band"), ""), "allowed for unattended operation");
    CHECK_EQ(json_int(json_get(j, "frames"), 0), 2);
    e = json_get(j, "heard");
    CHECK_EQ(json_count(e), 2);
    CHECK_EQ(json_int(json_get(e->child, "age"), -1), 5);
    CHECK_EQ(json_int(json_get(e->child, "to_us"), -1), 1);
    CHECK_STR(json_str(json_get(e->child, "utc"), "x"), "");
    CHECK_STR(json_str(json_get(e->child->next, "line"), ""), "W1AW>APRS:say \"hi\" \\o/");
    CHECK_STR(json_str(json_get(e->child->next, "utc"), ""), "12:34");
    e = json_get(j, "tries");
    CHECK_EQ(json_count(e), 1);
    CHECK_STR(json_str(json_get(e->child, "from"), ""), "W1AW-7");
    CHECK_EQ(json_int(json_get(e->child, "count"), 0), 1);
    CHECK_EQ(json_int(json_get(e->child, "answer"), 0), 1);
    e = json_get(j, "mail");
    CHECK_EQ(json_count(e), 2);
    CHECK_EQ(json_int(json_get(e->child, "n"), 0), 7);     /* newest first */
    CHECK_STR(json_str(json_get(e->child, "subject"), ""), "new \"one\"");
    CHECK_EQ(json_int(json_get(e->child->next, "read"), 0), 1);
    CHECK_STR(json_str(json_get(j, "card"), ""), "ok");
    check_short(snap_fn, &snap, n);
    /* counts out of range: kept to the arrays */
    snap.mon.n_heard = 1000;
    snap.mon.n_tries = -3;
    snap.n_msgs = 99999;
    snap.card = 77;
    n = bbs_json_snap(&snap, out, sizeof out);
    CHECK(n > 0);
    CHECK((j = parse(out)) != 0);
    CHECK_EQ(json_count(json_get(j, "heard")), BBS_HEARD);
    CHECK_EQ(json_count(json_get(j, "tries")), 0);
    CHECK_EQ(json_count(json_get(j, "mail")), BBS_MSGS);
    CHECK_STR(json_str(json_get(j, "card"), ""), "error");
}

/* the biggest copy: every list full, every string at its longest and all
 * of it characters that escape to two */
static void test_biggest(void)
{
    const struct json *j;
    int n;

    memset(&snap, 0, sizeof snap);
    fill(snap.call, BBS_CALL, '"');
    snap.call_state = -2;
    snap.hz = 0xFFFFFFFFu;
    snap.band = BBS_BAND_OUTSIDE;
    snap.now_s = 0xFFFFFFFFu;
    snap.mon.frames = snap.mon.requests = 0xFFFFFFFFu;
    snap.mon.n_heard = BBS_HEARD;
    for (int i = 0; i < BBS_HEARD; i++)
        fill(snap.mon.heard[i].line, BBS_LINE + 1, '\\');
    snap.mon.n_tries = BBS_TRIES;
    for (int i = 0; i < BBS_TRIES; i++) {
        fill(snap.mon.tries[i].from, BBS_CALL, '"');
        snap.mon.tries[i].count = 65535;
        snap.mon.tries[i].utc_min = 1439;
    }
    snap.card_err = -32768;
    snap.bad_files = snap.dropped = 65535;
    snap.n_msgs = BBS_MSGS;
    for (int i = 0; i < BBS_MSGS; i++) {
        snap.head[i].number = 65535;
        fill(snap.head[i].from, sizeof snap.head[i].from, '"');
        fill(snap.head[i].to, sizeof snap.head[i].to, '\\');
        fill(snap.head[i].subject, sizeof snap.head[i].subject, '"');
    }
    n = bbs_json_snap(&snap, out, BBS_JSON_MAX);
    CHECK(n > 0 && n < BBS_JSON_MAX);
    CHECK((j = parse(out)) != 0);
    CHECK_EQ(json_count(json_get(j, "mail")), BBS_MSGS);
    CHECK_EQ(strlen(json_str(json_get(json_get(j, "mail")->child, "subject"), "")), 40u);
    /* strings not ended inside their arrays are cut to them */
    memset(snap.call, 'A', sizeof snap.call);
    memset(snap.mon.heard[0].line, 'B', sizeof snap.mon.heard[0].line);
    memset(snap.head[0].subject, 'C', sizeof snap.head[0].subject);
    n = bbs_json_snap(&snap, out, BBS_JSON_MAX);
    CHECK(n > 0);
    CHECK((j = parse(out)) != 0);
    CHECK_EQ(strlen(json_str(json_get(j, "call"), "")), (unsigned)BBS_CALL);
}

static void test_msg(void)
{
    static o705_bbs_msg m;
    const struct json *j;
    int n;

    memset(&m, 0, sizeof m);
    m.number = 42;
    memcpy(m.from, "W1AW", 5);
    memcpy(m.to, "N0CALL", 7);
    memcpy(m.subject, "Hi \"you\"", 9);
    memcpy(m.body, "Line one\rC:\\path\r", 18);
    n = bbs_json_msg(&m, out, sizeof out);
    CHECK_STR(out, "{\"n\":42,\"read\":0,\"from\":\"W1AW\",\"to\":\"N0CALL\",\"subject\":\"Hi \\\"you\\\"\","
                   "\"body\":\"Line one\\rC:\\\\path\\r\"}");
    CHECK((j = parse(out)) != 0);
    CHECK_STR(json_str(json_get(j, "body"), ""), "Line one\rC:\\path\r");
    check_short(msg_fn, &m, n);
    /* the longest: every byte one that escapes to six */
    fill(m.from, sizeof m.from, '\x01');
    fill(m.to, sizeof m.to, '\x02');
    fill(m.subject, sizeof m.subject, '\x7f');
    fill(m.body, sizeof m.body, '\x1b');
    n = bbs_json_msg(&m, out, BBS_JSON_MAX);
    CHECK(n > 0 && n < BBS_JSON_MAX);
    CHECK((j = parse(out)) != 0);
    CHECK_EQ(strlen(json_str(json_get(j, "body"), "")), 512u);
    /* not ended: cut to the array */
    memset(m.body, 'x', sizeof m.body);
    memset(m.subject, 'y', sizeof m.subject);
    n = bbs_json_msg(&m, out, BBS_JSON_MAX);
    CHECK((j = parse(out)) != 0);
    CHECK_EQ(strlen(json_str(json_get(j, "body"), "")), 513u);
    CHECK_EQ(strlen(json_str(json_get(j, "subject"), "")), 41u);
}

static void test_off(void)
{
    CHECK_EQ(bbs_json_off(out, sizeof out), 13);
    CHECK_STR(out, "{\"started\":0}");
    CHECK_EQ(bbs_json_off(out, 13), -1);
    CHECK_STR(out, "");
}

int main(void)
{
    test_writer();
    test_snap();
    test_biggest();
    test_msg();
    test_off();
    return check_done("test_bbs_json");
}
