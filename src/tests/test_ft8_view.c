/* ft8_view.c: the FT8 page's slot bar, rows and waterfall marks */
#include "host.h"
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

int main(void)
{
    test_bar();
    return check_done("test_ft8_view");
}
