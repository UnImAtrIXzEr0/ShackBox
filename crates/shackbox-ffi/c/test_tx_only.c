/* A program that only SENDS, linked the way the firmware links the library
 * (unused sections dropped, -Wl,--gc-sections): it must not pull in any
 * receiver. The Makefile's test_tx_only_size checks its symbols: no static
 * of 4 kB or more (the Olivia receiver is 74 kB, the receivers' shared work
 * area most of a megabyte). Run here too so the samples are really used.
 *   make -C crates/shackbox-ffi/c test_tx_only_size */
#include <stdio.h>
#include "shackbox_jt65.h"
#include "shackbox_jt9.h"
#include "shackbox_olivia.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void)
{
    int16_t buf[480];
    long sum = 0;

    CHECK(sbx_olivia_tx_config(8, 500, 24000, 1500, 8000) == 0);
    CHECK(sbx_olivia_tx_send("CQ DE K1ABC K") == 13);
    sbx_olivia_tx_start();
    sbx_olivia_tx_finish();
    int got;
    while ((got = sbx_olivia_tx_freq(buf, 480)) > 0)
        for (int i = 0; i < got; i++) sum += buf[i] != 0;
    CHECK(sum > 0);
    CHECK(sbx_olivia_tx_active() == 0);

    sum = 0;
    CHECK(sbx_jt65_tx_start("CQ K1ABC FN20", 0, 1500) == 0);
    while ((got = sbx_jt65_tx_next(buf, 480)) > 0)
        for (int i = 0; i < got; i++) sum += buf[i] != 0;
    CHECK(sum > 0);
    CHECK(sbx_jt65_tx_busy() == 0);
    CHECK(sbx_jt65_audio_start("CQ K1ABC FN20", 0, 12000, 14000, 8000) == 0);
    CHECK(sbx_jt65_audio_next(buf, 480) == 480);

    sum = 0;
    CHECK(sbx_jt9_tx_start("CQ K1ABC FN20", 1500) == 0);
    while ((got = sbx_jt9_tx_next(buf, 480)) > 0)
        for (int i = 0; i < got; i++) sum += buf[i] != 0;
    CHECK(sum > 0);
    CHECK(sbx_jt9_tx_busy() == 0);
    CHECK(sbx_jt9_audio_start("CQ K1ABC FN20", 12000, 14000, 8000) == 0);
    CHECK(sbx_jt9_audio_next(buf, 480) == 480);

    if (fails) return 1;
    printf("PASS transmit-only program: Olivia, JT65, JT9\n");
    return 0;
}
