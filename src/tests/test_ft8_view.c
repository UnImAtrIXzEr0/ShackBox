/* ft8_view.c: the FT8 page's slot bar, rows and waterfall marks */
#include "host.h"
#include "../app/ft8_slot.c"
#include "../app/ft8_view.c"

static void test_bar(void)
{
    struct ft8_bar b;

    /* no time: nothing to show */
    ft8_bar(-1, FT8_RX_NO_TIME, 0, 72, &b);
    CHECK_EQ(b.parity, -1);
    CHECK_EQ(b.fill, 0);
    CHECK_EQ(b.left_s, 0);
    CHECK_EQ(b.colour, FT8_BAR_WAIT);

    /* 12:00:00.000: an even slot's start, all 15 s to go */
    ft8_bar(12 * 3600000, FT8_RX_LISTENING, 0, 72, &b);
    CHECK_EQ(b.parity, 0);
    CHECK_EQ(b.fill, 0);
    CHECK_EQ(b.left_s, 15);
    CHECK_EQ(b.colour, FT8_BAR_RX);

    /* :07.5 of it: half the bar, 8 s left (rounded up) */
    ft8_bar(12 * 3600000 + 7500, FT8_RX_LISTENING, 0, 72, &b);
    CHECK_EQ(b.fill, 36);
    CHECK_EQ(b.left_s, 8);

    /* :14.999: all but the last pixel, 1 s left */
    ft8_bar(12 * 3600000 + 14999, FT8_RX_LISTENING, 0, 72, &b);
    CHECK_EQ(b.fill, 71);
    CHECK_EQ(b.left_s, 1);

    /* :15 and :45 odd, :30 even */
    ft8_bar(12 * 3600000 + 15000, FT8_RX_DECODING, 0, 72, &b);
    CHECK_EQ(b.parity, 1);
    CHECK_EQ(b.colour, FT8_BAR_DECODE);
    CHECK_EQ(b.left_s, 15);
    ft8_bar(12 * 3600000 + 30000, FT8_RX_WAITING, 0, 72, &b);
    CHECK_EQ(b.parity, 0);
    CHECK_EQ(b.colour, FT8_BAR_WAIT);
    ft8_bar(12 * 3600000 + 45000 + 3000, FT8_RX_LISTENING, 0, 72, &b);
    CHECK_EQ(b.parity, 1);
    CHECK_EQ(b.left_s, 12);

    /* the day's last slot (23:59:45, slot 5759) is odd; on the air: TX */
    ft8_bar(86400000 - 1, FT8_RX_LISTENING, 1, 72, &b);
    CHECK_EQ(b.parity, 1);
    CHECK_EQ(b.colour, FT8_BAR_TX);
    CHECK_EQ(b.left_s, 1);
}

static void test_rows(void)
{
    char g[5];

    /* to us, from us, a hashed call we know: red */
    CHECK_EQ(ft8_kind("N0CALL W1AW FN31", "N0CALL"), FT8_ME);
    CHECK_EQ(ft8_kind("W1AW N0CALL R-07", "N0CALL"), FT8_ME);
    CHECK_EQ(ft8_kind("<N0CALL> W1AW RR73", "N0CALL"), FT8_ME);
    CHECK_EQ(ft8_kind("CQ N0CALL FN31", "N0CALL"), FT8_ME);     /* our own, heard */
    /* not quite us: another call, a longer one, a part */
    CHECK_EQ(ft8_kind("N0CALLX W1AW FN31", "N0CALL"), FT8_PLAIN);
    CHECK_EQ(ft8_kind("N0CAL W1AW FN31", "N0CALL"), FT8_PLAIN);
    CHECK_EQ(ft8_kind("<...> W1AW RR73", "N0CALL"), FT8_PLAIN);
    CHECK_EQ(ft8_kind("<> W1AW RR73", "N0CALL"), FT8_PLAIN);
    /* CQ, any kind */
    CHECK_EQ(ft8_kind("CQ W1AW FN31", "N0CALL"), FT8_CQ);
    CHECK_EQ(ft8_kind("CQ DX W1AW FN31", "N0CALL"), FT8_CQ);
    CHECK_EQ(ft8_kind("CQ W1AW FN31", ""), FT8_CQ);
    CHECK_EQ(ft8_kind("CQDX W1AW", ""), FT8_PLAIN);
    /* no call of ours set: nothing is to us */
    CHECK_EQ(ft8_kind("N0CALL W1AW FN31", ""), FT8_PLAIN);
    CHECK_EQ(ft8_kind("", "N0CALL"), FT8_PLAIN);

    /* the locator at the end */
    CHECK_EQ(ft8_msg_grid("CQ W1AW FN31", g), 0);
    CHECK(host_same(g, "FN31"));
    CHECK_EQ(ft8_msg_grid("CQ POTA W1AW FN31", g), 0);
    CHECK(host_same(g, "FN31"));
    CHECK_EQ(ft8_msg_grid("N0CALL W1AW EM12", g), 0);
    CHECK(host_same(g, "EM12"));
    CHECK_EQ(ft8_msg_grid("N0CALL W1AW R AR09", g), 0);
    CHECK(host_same(g, "AR09"));
    /* none: reports, RR73, 73, a grid alone, not a locator */
    CHECK_EQ(ft8_msg_grid("N0CALL W1AW -07", g), -1);
    CHECK_EQ(ft8_msg_grid("N0CALL W1AW R-07", g), -1);
    CHECK_EQ(ft8_msg_grid("N0CALL W1AW RR73", g), -1);
    CHECK_EQ(ft8_msg_grid("N0CALL W1AW RRR", g), -1);
    CHECK_EQ(ft8_msg_grid("N0CALL W1AW 73", g), -1);
    CHECK_EQ(ft8_msg_grid("W1AW FN31", g), -1);
    CHECK_EQ(ft8_msg_grid("CQ W1AW SN31", g), -1);
    CHECK_EQ(ft8_msg_grid("CQ W1AW FN31AB", g), -1);
    CHECK_EQ(ft8_msg_grid("CQ W1AW fn31", g), -1);
    CHECK_EQ(ft8_msg_grid("", g), -1);
}

int main(void)
{
    test_bar();
    test_rows();
    return check_done("test_ft8_view");
}
