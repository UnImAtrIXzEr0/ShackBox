/* tx_guard.c built for a J radio (TX_GUARD_RADIO_JP 1): Japan's plan from
 * power-on, and nothing can choose another. test_tx_guard.c has the edges. */
#define TX_GUARD_RADIO_JP 1
#include "host.h"
#include "lib.h"
#include "../drivers/tx_guard.c"

/* The tests here were written for transmit allowed: each fresh start
 * also turns SET > Function > Transmit ON and Max TX Power to 100 %, so
 * the build's ceiling (TX_GUARD_POWER_MAX_PCT) is the one in force.
 * test_tx_enable.c checks the switch OFF and the 1 % default themselves. */
static void init_transmit_on(void)
{
    tx_guard_init();
    tx_guard_set_enabled(1);
    tx_guard_set_max_power(100);
}
#define tx_guard_init init_transmit_on

#define MHZ(x) ((uint32_t)((x) * 1000000.0 + 0.5))

static int ok(uint32_t hz, int mode)
{
    return tx_guard_freq(hz, mode, 0) == TXG_OK;
}

static void power_on(void)
{
    /* as the program starts: no tx_guard_init (the firmware calls none) */
    CHECK(tx_guard_radio_jp());
    CHECK_EQ(tx_guard_region(), TXG_REGION_JP);
    CHECK(!ok(MHZ(146.520), RADIO_FM));
    CHECK(ok(MHZ(145.000), RADIO_FM));
    /* the saved setting at start, the USB console: nothing widens it */
    CHECK_EQ(tx_guard_set_region(TXG_REGION_US, 1), -1);
    CHECK_EQ(tx_guard_set_region(TXG_REGION_US, 0), -1);
    CHECK_EQ(tx_guard_region_may(TXG_REGION_US, 1), -1);
    CHECK_EQ(tx_guard_region_may(TXG_REGION_JP, 0), 0);
    CHECK_EQ(tx_guard_region(), TXG_REGION_JP);
    CHECK_EQ(tx_guard_set_region(TXG_REGION_JP, 0), 0);
    CHECK(!ok(MHZ(7.250), RADIO_CW));
    CHECK(ok(MHZ(7.100), RADIO_CW));
    /* the tests' fresh start is power-on too */
    tx_guard_init();
    CHECK(tx_guard_radio_jp());
    CHECK_EQ(tx_guard_region(), TXG_REGION_JP);
    CHECK_EQ(tx_guard_set_region(TXG_REGION_US, 1), -1);
    CHECK(!ok(MHZ(445.000), RADIO_FM));
    CHECK(ok(MHZ(433.000), RADIO_FM));
}

int main(void)
{
    power_on();
    return check_done("test_tx_guard_jp");
}
