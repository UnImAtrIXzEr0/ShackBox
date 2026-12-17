/* wdt.c on the host's registers: the writes, their keys and their order;
 * and the kick rule of rtos/watchdog.c (watchdog_hw_kick_ok) */
#include "host.h"
#include "../drivers/wdt.c"
#include "watchdog.h"

/* the 16-bit writes to the WDT, in order: the host's registers keep only
 * the last, so each is recorded by reading the cell back after the call */
static uint16_t wtcsr(void) { return REG16(0xFCFE0000); }
static uint16_t wtcnt(void) { return REG16(0xFCFE0002); }
static uint16_t wrcsr(void) { return REG16(0xFCFE0004); }

int main(void)
{
    /* off until started: a kick writes nothing */
    CHECK(!wdt_running());
    wdt_kick();
    CHECK_EQ(wtcnt(), 0);

    /* started: watchdog mode, the slowest clock (131 ms), counting, the
     * reset on; each write with its key */
    REG16(0xFCFE0002) = 0x5A33;         /* a count left from before */
    wdt_start();
    CHECK(wdt_running());
    CHECK_EQ(wtcsr(), 0xA500 | 0x40 | 0x20 | 0x07);
    CHECK_EQ(wrcsr(), 0x5A00 | 0x40);
    CHECK_EQ(wtcnt(), 0x5A00);
    CHECK_EQ(WDT_TIMEOUT_MS, 256u * 16384 / 32000);

    REG16(0xFCFE0002) = 0x5A80;         /* counted on */
    wdt_kick();
    CHECK_EQ(wtcnt(), 0x5A00);

    /* stopped: counting off, the reset off; kicks do nothing more */
    wdt_stop();
    CHECK(!wdt_running());
    CHECK_EQ(wtcsr() & 0x20, 0);
    CHECK_EQ(wtcsr() >> 8, 0xA5);
    CHECK_EQ(wrcsr(), 0x5A00);
    REG16(0xFCFE0002) = 0x5A10;
    wdt_kick();
    CHECK_EQ(wtcnt(), 0x5A10);

    /* after a WDT reset: WOVF seen once, then cleared with the 0xA5 key */
    REG16(0xFCFE0004) = 0x80;
    CHECK(wdt_was_reset());
    CHECK_EQ(wrcsr(), 0xA500);
    REG16(0xFCFE0004) = 0x00;
    CHECK(!wdt_was_reset());

    /* the kick rule: kicked while the remote task is fed; still kicked
     * through the software watchdog's own time (it recovers to BOOT.BIN
     * itself), and a while more for the recovery to run; then not, so
     * that a recovery that hangs ends in the chip's reset */
    CHECK(watchdog_hw_kick_ok(0));
    CHECK(watchdog_hw_kick_ok(WATCHDOG_SECONDS * 10));
    CHECK(watchdog_hw_kick_ok(WATCHDOG_SECONDS * 10 + WATCHDOG_HW_GRACE * 10 - 1));
    CHECK(!watchdog_hw_kick_ok(WATCHDOG_SECONDS * 10 + WATCHDOG_HW_GRACE * 10));
    return check_done("test_wdt");
}
