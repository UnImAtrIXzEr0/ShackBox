/* The watchdog of FreeRTOS programs and the way back to BOOT.BIN
 * (watchdog.c). */
#ifndef WATCHDOG_H
#define WATCHDOG_H

#include <stdint.h>

#define WATCHDOG_SECONDS 5

/* The chip's watchdog (drivers/wdt.h), when on, is kicked by this
 * watchdog's interrupt (every 2 ms) as long as the remote task has been
 * fed within WATCHDOG_SECONDS + WATCHDOG_HW_GRACE s: past WATCHDOG_SECONDS
 * this watchdog recovers to BOOT.BIN itself (and stops the chip's first);
 * if that recovery hangs, or interrupts stay off, the kicks end and the
 * chip resets within 131 ms. @starving: tenths of a second unfed. */
#define WATCHDOG_HW_GRACE 3
static inline int watchdog_hw_kick_ok(uint32_t starving)
{
    return starving < (WATCHDOG_SECONDS + WATCHDOG_HW_GRACE) * 10;
}
/* the chip's watchdog on (if this watchdog runs) or off, now */
void watchdog_hw(int on);

void watchdog_start(void);              /* the remote task, before its loop */
void watchdog_feed(void);               /* the remote task, every round */
/* switching off: the tasks stop, and POWER may be held for long */
void watchdog_stop(void);

/* Everything stops; BOOT.BIN starts again in remote mode and shows @why.
 * From anywhere: a task, an interrupt, an exception (start.S). */
void __attribute__((noreturn)) rtos_recover(const char *why);

#endif
