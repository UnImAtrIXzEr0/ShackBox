/* dv_cs.c: D-STAR's call sign fields, taken or refused, and the header
 * they would make (placeholder calls only) */
#include "host.h"
#include "../app/dv_cs.c"

static char o[DV_CS_LEN + 1];

#define OK(f, in, want) do { CHECK(dv_cs_take(f, in, o) == 0); CHECK_STR(o, want); } while (0)
#define BAD(f, in) do { CHECK(dv_cs_take(f, in, o) != 0); CHECK_STR(o, ""); } while (0)

static void test_chars(void)
{
    CHECK(dv_cs_char_ok('A'));
    CHECK(dv_cs_char_ok('9'));
    CHECK(dv_cs_char_ok(' '));
    CHECK(dv_cs_char_ok('/'));
    CHECK(!dv_cs_char_ok('a'));         /* capitals by then */
    CHECK(!dv_cs_char_ok('-'));
    CHECK(!dv_cs_char_ok('.'));
    CHECK(!dv_cs_char_ok(0));
}

static void test_ur(void)
{
    OK(DV_CS_UR, "CQCQCQ", "CQCQCQ  ");
    OK(DV_CS_UR, "cqcqcq", "CQCQCQ  ");
    OK(DV_CS_UR, "W1AW", "W1AW    ");
    OK(DV_CS_UR, "N0CALL  ", "N0CALL  ");       /* trailing spaces: the padding */
    OK(DV_CS_UR, "U", "       U");               /* a command alone: position 8 */
    OK(DV_CS_UR, "e", "       E");
    OK(DV_CS_UR, "I", "       I");
    OK(DV_CS_UR, "       U", "       U");        /* typed in full */
    OK(DV_CS_UR, "REF001CL", "REF001CL");
    OK(DV_CS_UR, "/N0CALLB", "/N0CALLB");
    BAD(DV_CS_UR, "");
    BAD(DV_CS_UR, "   ");
    BAD(DV_CS_UR, "CQCQCQCQX");                 /* 9 */
    BAD(DV_CS_UR, "W1AW-1");
    BAD(DV_CS_UR, "W1AW.");
    BAD(DV_CS_UR, "X");                         /* not a command */

    CHECK_EQ(dv_cs_ur_kind("CQCQCQ  "), DV_UR_CQ);
    CHECK_EQ(dv_cs_ur_kind("CQCQCQ"), DV_UR_CQ);
    CHECK_EQ(dv_cs_ur_kind("W1AW    "), DV_UR_CALL);
    CHECK_EQ(dv_cs_ur_kind("/N0CALLB"), DV_UR_ROUTE);
    CHECK_EQ(dv_cs_ur_kind("REF001CL"), DV_UR_LINK);
    CHECK_EQ(dv_cs_ur_kind("       U"), DV_UR_UNLINK);
    CHECK_EQ(dv_cs_ur_kind("       E"), DV_UR_ECHO);
    CHECK_EQ(dv_cs_ur_kind("       I"), DV_UR_INFO);
    CHECK_EQ(dv_cs_ur_kind("       X"), DV_UR_NONE);
    CHECK_EQ(dv_cs_ur_kind(""), DV_UR_NONE);
    CHECK_EQ(dv_cs_ur_kind(0), DV_UR_NONE);
    CHECK_STR(dv_cs_ur_kind_name(DV_UR_LINK), "Link");
    CHECK_STR(dv_cs_ur_kind_name(99), "");
    CHECK_STR(dv_cs_ur_kind_name(-1), "");
}

static void test_rpt(void)
{
    OK(DV_CS_R1, "N0CALL B", "N0CALL B");       /* module in 8 already */
    OK(DV_CS_R1, "W1AW B", "W1AW   B");         /* after a space: to 8 */
    OK(DV_CS_R1, "w1aw c", "W1AW   C");
    OK(DV_CS_R1, "W1AW   A", "W1AW   A");
    OK(DV_CS_R1, "AB1CDEFA", "AB1CDEFA");        /* 7 + module */
    OK(DV_CS_R1, "", "");                       /* not set: simplex */
    OK(DV_CS_R1, "  ", "");
    OK(DV_CS_R1, "DIRECT", "");
    OK(DV_CS_R1, "direct", "");
    OK(DV_CS_R2, "N0CALL G", "N0CALL G");
    OK(DV_CS_R2, "W1AW G", "W1AW   G");
    OK(DV_CS_R2, "", "");
    BAD(DV_CS_R1, "W1AW G");                    /* R1 a gateway */
    BAD(DV_CS_R2, "W1AW B");                    /* R2 not one */
    BAD(DV_CS_R1, "N0CALLB");                   /* no space: where is the module? */
    BAD(DV_CS_R1, "W1AW");
    BAD(DV_CS_R1, "W1AW 1");                    /* a digit for a module */
    BAD(DV_CS_R1, "W1AW BC");
    BAD(DV_CS_R1, "W1 AW B");
    BAD(DV_CS_R1, " W1AW B");                   /* a space first */
    BAD(DV_CS_R1, "W1 B");                      /* too short a call */
    BAD(DV_CS_R1, "NOCALL B");                  /* no digit */
    BAD(DV_CS_R1, "123 B");                     /* no letter */
    BAD(DV_CS_R1, "W1/AW B");
    BAD(DV_CS_R1, "ABCDEFG1B");                 /* 9 */
    BAD(DV_CS_R1, "W1AW  B ");                  /* 7 trimmed: a space, then B, not in 8 */

    CHECK(dv_cs_pair("", "") == 0);
    CHECK(dv_cs_pair("N0CALL B", "") == 0);
    CHECK(dv_cs_pair("N0CALL B", "N0CALL G") == 0);
    CHECK(dv_cs_pair("", "N0CALL G") != 0);
    CHECK(dv_cs_pair("N0CALL B", "W1AW   G") != 0);

    CHECK_EQ(dv_cs_gateway("N0CALL B", o), 0);
    CHECK_STR(o, "N0CALL G");
    CHECK_EQ(dv_cs_gateway("w1aw   c", o), 0);
    CHECK_STR(o, "W1AW   G");
    CHECK_EQ(dv_cs_gateway("W1AW", o), -1);
    CHECK_STR(o, "");
    CHECK_EQ(dv_cs_gateway("", o), -1);
    CHECK_EQ(dv_cs_gateway("W1-AW  B", o), -1);
}

static void test_heard(void)
{
    char r1[DV_CS_LEN + 1], r2[DV_CS_LEN + 1];

    /* as the log keeps them: trailing spaces cut */
    CHECK_EQ(dv_cs_from_heard("N0CALL B", "N0CALL G", r1, r2), 0);
    CHECK_STR(r1, "N0CALL B");
    CHECK_STR(r2, "N0CALL G");
    CHECK_EQ(dv_cs_from_heard("N0CALL G", "N0CALL B", r1, r2), 0);     /* the other way round */
    CHECK_STR(r1, "N0CALL B");
    CHECK_STR(r2, "N0CALL G");
    CHECK_EQ(dv_cs_from_heard("W1AW   C", "", r1, r2), 0);
    CHECK_STR(r1, "W1AW   C");
    CHECK_STR(r2, "W1AW   G");
    CHECK_EQ(dv_cs_from_heard("DIRECT", "DIRECT", r1, r2), -1);
    CHECK_STR(r1, "");
    CHECK_STR(r2, "");
    CHECK_EQ(dv_cs_from_heard("", "", r1, r2), -1);
    CHECK_EQ(dv_cs_from_heard(0, 0, r1, r2), -1);
    CHECK_EQ(dv_cs_from_heard("N0CALL G", "", r1, r2), -1);           /* a gateway alone */
    CHECK_EQ(dv_cs_from_heard("N0CALL", "", r1, r2), -1);             /* no module */
    CHECK_EQ(dv_cs_from_heard("ABCDEFGHIJ", "", r1, r2), -1);         /* too long */
    CHECK_STR(r1, "");
}

static void test_my(void)
{
    char n[DV_CS_NOTE_LEN + 1];

    OK(DV_CS_MY, "N0CALL", "N0CALL  ");
    OK(DV_CS_MY, "w1aw", "W1AW    ");
    OK(DV_CS_MY, "N0CALL/P", "N0CALL/P");
    OK(DV_CS_MY, "", "");
    BAD(DV_CS_MY, "N0CALL/PP");                 /* 9 */
    BAD(DV_CS_MY, "W1");
    BAD(DV_CS_MY, "NOCALL");
    BAD(DV_CS_MY, "/W1AW");
    BAD(DV_CS_MY, "W1AW/");
    BAD(DV_CS_MY, "W1//AW");
    BAD(DV_CS_MY, "W1 AW");
    BAD(DV_CS_MY, " W1AW");

    CHECK(dv_cs_take(DV_CS_NOTE, "705", n) == 0);
    CHECK_STR(n, "705 ");
    CHECK(dv_cs_take(DV_CS_NOTE, "a/b", n) == 0);
    CHECK_STR(n, "A/B ");
    CHECK(dv_cs_take(DV_CS_NOTE, "", n) == 0);
    CHECK_STR(n, "");
    CHECK(dv_cs_take(DV_CS_NOTE, "70 5", n) == 0);
    CHECK_STR(n, "70 5");
    CHECK(dv_cs_take(DV_CS_NOTE, "70555", n) != 0);
    CHECK_STR(n, "");
    CHECK(dv_cs_take(DV_CS_NOTE, "7#", n) != 0);
    CHECK(dv_cs_take(99, "X", n) != 0);
    CHECK(dv_cs_take(-1, "X", n) != 0);
    CHECK(dv_cs_take(DV_CS_UR, 0, n) != 0);
}

static void test_header(void)
{
    struct dv_cs_header h;
    char none[8] = { 0 };
    char ur[8] = { 'W', '1', 'A', 'W', ' ', ' ', ' ', ' ' };
    char r1[8] = { 'N', '0', 'C', 'A', 'L', 'L', ' ', 'B' };
    char r2[8] = { 'N', '0', 'C', 'A', 'L', 'L', ' ', 'G' };
    char r2x[8] = { 'W', '1', 'A', 'W', ' ', ' ', ' ', 'G' };
    char my[8] = { 'W', '1', 'A', 'W', 0, 0, 0, 0 };
    char note[4] = { '7', '0', '5', 0 };
    char bad[8] = { 'w', '-', '1', 0, 0, 0, 0, 0 };

    /* nothing saved: CQ, simplex, MY from My Station */
    dv_cs_header(none, none, none, none, none, "N0CALL", &h);
    CHECK_STR(h.ur, "CQCQCQ  ");
    CHECK_STR(h.r1, "DIRECT  ");
    CHECK_STR(h.r2, "DIRECT  ");
    CHECK_STR(h.my, "N0CALL  ");
    CHECK_STR(h.note, "    ");
    /* My Station's call too long for MY, or none */
    dv_cs_header(none, none, none, none, none, "N0CALL/QRP", &h);
    CHECK_STR(h.my, "");
    dv_cs_header(none, none, none, none, none, "", &h);
    CHECK_STR(h.my, "");
    dv_cs_header(none, none, none, none, none, 0, &h);
    CHECK_STR(h.my, "");
    /* all set */
    dv_cs_header(ur, r1, r2, my, note, "N0CALL", &h);
    CHECK_STR(h.ur, "W1AW    ");
    CHECK_STR(h.r1, "N0CALL B");
    CHECK_STR(h.r2, "N0CALL G");
    CHECK_STR(h.my, "W1AW    ");
    CHECK_STR(h.note, "705 ");
    /* a repeater without its gateway: R2 blank; another's gateway: blank */
    dv_cs_header(ur, r1, none, my, note, 0, &h);
    CHECK_STR(h.r2, "        ");
    dv_cs_header(ur, r1, r2x, my, note, 0, &h);
    CHECK_STR(h.r1, "N0CALL B");
    CHECK_STR(h.r2, "        ");
    /* not good in the settings: as not set */
    dv_cs_header(bad, bad, bad, bad, bad, 0, &h);
    CHECK_STR(h.ur, "CQCQCQ  ");
    CHECK_STR(h.r1, "DIRECT  ");
    CHECK_STR(h.my, "");
    CHECK_STR(h.note, "    ");
    dv_cs_header(0, 0, 0, 0, 0, 0, &h);
    CHECK_STR(h.ur, "CQCQCQ  ");
    CHECK_STR(h.r2, "DIRECT  ");
}

static void test_field(void)
{
    char full[8] = { 'N', '0', 'C', 'A', 'L', 'L', ' ', 'B' };
    char t[DV_CS_LEN + 1];

    dv_cs_field(full, 8, t);
    CHECK_STR(t, "N0CALL B");
    dv_cs_field("W1AW", 8, t);
    CHECK_STR(t, "W1AW");
    dv_cs_field("", 8, t);
    CHECK_STR(t, "");
    dv_cs_trim("W1AW    ", 8, t);
    CHECK_STR(t, "W1AW");
    dv_cs_trim("       U", 8, t);
    CHECK_STR(t, "       U");
    dv_cs_trim("        ", 8, t);
    CHECK_STR(t, "");
}

int main(void)
{
    test_chars();
    test_ur();
    test_rpt();
    test_heard();
    test_my();
    test_header();
    test_field();
    return check_done("test_dv_cs");
}
