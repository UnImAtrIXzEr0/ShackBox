/* kmem.c: KEYER.TXT's lines into the memories and back, and the send
 * path: nothing is sent while Transmit is OFF (tx_guard says so first),
 * and with it ON the send is still refused (no CW keying path yet), never
 * keyed. The library (sbx_kmem_*) is a stand-in here that keeps the text
 * and fills {CALL} only; the library's own tests cover its rules.
 * Made-up calls only (N0CALL, K1ABC). */
#include "host.h"
#include "lib.h"
#include "../drivers/tx_guard.c"
#include "../app/kmem.c"

/* @w in @s, or 0 (no strstr in lib.h) */
static const char *find(const char *s, const char *w)
{
    int n = (int)strlen(w);

    for (; *s; s++)
        if (!memcmp(s, w, (unsigned)n))
            return s;
    return 0;
}

static char mem[KMEM_N][KMEM_LEN];
static int expand_calls;

int sbx_kmem_set(int i, const char *text)
{
    if (i < 0 || i >= KMEM_N || strlen(text) >= KMEM_LEN)
        return -5;
    if (strchr(text, '{') && !find(text, "{CALL}") && !find(text, "{MYCALL}"))
        return -1;                      /* an unknown field */
    format(mem[i], KMEM_LEN, "%s", text);
    return 0;
}

int sbx_kmem_get(int i, char *out, int cap)
{
    if (i < 0 || i >= KMEM_N)
        return -5;
    format(out, cap, "%s", mem[i]);
    return (int)strlen(out);
}

int sbx_kmem_expand(int i, const struct sbx_kmem_ctx *ctx, int cut, char *out, int cap)
{
    const char *f = find(mem[i], "{CALL}");

    expand_calls++;
    if (f && (!ctx->call || !ctx->call[0]))
        return -3;                      /* an empty field */
    if (f)
        format(out, cap, "%s%s", ctx->call, f + 6), memmove(out + (f - mem[i]), out, strlen(out) + 1),
            memcpy(out, mem[i], (unsigned)(f - mem[i]));  /* no %.*s in lib.c */
    else
        format(out, cap, "%s", mem[i]);
    return (int)strlen(out);
}


static void test_parse(void)
{
    static const char t[] = "# a comment\r\n1=CQ TEST {MYCALL}\n3=TU {CALL}  \n\n9=NO\nX=NO\n2={BAD}\n8=73";
    int bad = 0;

    memset(mem, 0, sizeof mem);
    CHECK_EQ(kmem_parse(t, (int)sizeof t - 1, &bad), 3);
    CHECK_EQ(bad, 3);                   /* 9=, X=, the unknown field */
    CHECK_STR(mem[0], "CQ TEST {MYCALL}");
    CHECK_STR(mem[2], "TU {CALL}");     /* the spaces at the end gone */
    CHECK_STR(mem[7], "73");            /* the last line, no end */
    CHECK_STR(mem[1], "");              /* refused: kept as it was */
    CHECK_EQ(kmem_parse("", 0, &bad), 0);
    CHECK_EQ(bad, 0);
    {
        char longline[200];

        memset(longline, 'E', sizeof longline);
        longline[0] = '4';
        longline[1] = '=';
        CHECK_EQ(kmem_parse(longline, (int)sizeof longline, &bad), 0);
        CHECK_EQ(bad, 1);
    }
}

static void test_format(void)
{
    char out[KMEM_TEXT_MAX];
    int bad, n;

    memset(mem, 0, sizeof mem);
    sbx_kmem_set(0, "CQ FD {MYCALL}");
    sbx_kmem_set(5, "{CALL} 5NN");
    n = kmem_format(out, sizeof out);
    CHECK(n > 0);
    CHECK(find(out, "\n1=CQ FD {MYCALL}\n") != 0);
    CHECK(find(out, "\n6={CALL} 5NN\n") != 0);
    CHECK(find(out, "\n8=\n") != 0);
    /* read back: the same memories */
    memset(mem, 0, sizeof mem);
    CHECK_EQ(kmem_parse(out, n, &bad), KMEM_N);
    CHECK_EQ(bad, 0);
    CHECK_STR(mem[0], "CQ FD {MYCALL}");
    CHECK_STR(mem[5], "{CALL} 5NN");
    CHECK_EQ(kmem_format(out, 20), -1);         /* too small: no half file */
    /* the largest memories fit in KEYER.TXT's room */
    for (int i = 0; i < KMEM_N; i++) {
        char t[KMEM_LEN];

        memset(t, 'T', sizeof t - 1);
        t[sizeof t - 1] = 0;
        CHECK_EQ(sbx_kmem_set(i, t), 0);
    }
    CHECK(kmem_format(out, sizeof out) > 0);
}

static void test_send(void)
{
    struct sbx_kmem_ctx c = { .mycall = "N0CALL", .call = "K1ABC", .rst = "599", .serial = 1 };
    char out[KMEM_LEN * 2];

    memset(mem, 0, sizeof mem);
    sbx_kmem_set(0, "TU {CALL}");
    tx_guard_init();                    /* power-on: Transmit OFF */

    /* OFF: refused by tx_guard's switch, the text made (shown) but not sent */
    CHECK_EQ(kmem_send(0, &c, SBX_KMEM_CUT_NONE, out, sizeof out), TXG_TX_OFF);
    CHECK_STR(out, "TU K1ABC");
    /* ON: still refused, locked (no CW keying path), with the note */
    tx_guard_set_enabled(TXG_ENABLE_ON);
    CHECK_EQ(kmem_send(0, &c, SBX_KMEM_CUT_NONE, out, sizeof out), TXG_LOCKED);
    {
        char note[64];

        CHECK_EQ(tx_guard_note(note, sizeof note), 1);
        CHECK(find(note, "CW keyer") != 0);
    }
    /* a message that cannot be made asks nothing of tx_guard */
    c.call = "";
    CHECK_EQ(kmem_send(0, &c, SBX_KMEM_CUT_NONE, out, sizeof out), -3);
    CHECK_EQ(kmem_send(KMEM_N, &c, SBX_KMEM_CUT_NONE, out, sizeof out), -5);
    CHECK_EQ(kmem_send(-1, &c, SBX_KMEM_CUT_NONE, out, sizeof out), -5);
    /* OFF again: OFF is the answer, whatever else */
    c.call = "K1ABC";
    tx_guard_set_enabled(0);
    CHECK_EQ(kmem_send(0, &c, SBX_KMEM_CUT_ALL, out, sizeof out), TXG_TX_OFF);
}

int main(void)
{
    test_parse();
    test_format();
    test_send();
    return check_done("test_kmem");
}
