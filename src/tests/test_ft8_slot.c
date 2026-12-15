/* ft8_slot.c: UTC from the GPS, joining a slot, the decodes kept */
#include "host.h"
#include "../app/ft8_slot.c"

int main(void)
{
    struct ft8_lines l = { 0 };
    struct ft8_line x = { "CQ NF3R FN20", -7, 541, 0 }, y;

    /* the RMC's time plus how long ago it came */
    CHECK_EQ(ft8_utc_ms(20, 19, 0, 5000, 5250), ((20 * 60 + 19) * 60) * 1000 + 250);
    CHECK_EQ(ft8_utc_ms(0, 0, 0, 100, 100), 0);
    CHECK_EQ(ft8_utc_ms(23, 59, 59, 0, 1500), 500);              /* past midnight */
    CHECK_EQ(ft8_utc_ms(12, 0, 0, 0, 3001), -1);                 /* too old */
    CHECK_EQ(ft8_utc_ms(12, 0, 0, 0xFFFFFF00u, 0x100), 12 * 3600000 + 0x200);   /* ticks wrapped */
    CHECK_EQ(ft8_utc_ms(24, 0, 0, 0, 0), -1);
    CHECK_EQ(ft8_utc_ms(-1, 0, 0, 0, 0), -1);

    /* a slot is joined in its first second, else waited for */
    CHECK_EQ(ft8_slot_late(-1), -1);
    CHECK_EQ(ft8_slot_late(0), 0);
    CHECK_EQ(ft8_slot_late(15000 * 7 + 40), 40);
    CHECK_EQ(ft8_slot_late(15000 * 7 + 1000), 1000);
    CHECK_EQ(ft8_slot_late(15000 * 7 + 1001), -1);
    CHECK_EQ(ft8_slot_late(15000 * 7 + 14999), -1);
    CHECK_EQ(ft8_slot_late(86400000 - 1), -1);

    /* its first sample, back from the newest */
    CHECK_EQ(ft8_slot_first(100000, 250, 16000), 96000u);
    CHECK_EQ(ft8_slot_first(100000, 0, 16000), 100000u);
    CHECK_EQ(ft8_slot_first(1000, 250, 16000), (uint32_t)(1000 - 4000));    /* the count wraps: the ring index still right */

    /* the decodes: in order, the oldest gone after FT8_LINES */
    CHECK_EQ(ft8_lines_get(&l, 0, &y), -1);
    for (int i = 0; i < FT8_LINES + 5; i++) {
        x.slot_s = (uint32_t)i;
        ft8_lines_put(&l, &x);
    }
    CHECK_EQ(l.seq, (uint32_t)FT8_LINES + 5);
    CHECK_EQ(ft8_lines_get(&l, 4, &y), -1);
    CHECK_EQ(ft8_lines_get(&l, 5, &y), 0);
    CHECK_EQ(y.slot_s, 5u);
    CHECK_EQ(ft8_lines_get(&l, FT8_LINES + 4, &y), 0);
    CHECK_EQ(y.slot_s, (uint32_t)FT8_LINES + 4);
    CHECK(host_same(y.text, "CQ NF3R FN20"));
    CHECK_EQ(ft8_lines_get(&l, FT8_LINES + 5, &y), -1);

    return check_done("test_ft8_slot");
}
