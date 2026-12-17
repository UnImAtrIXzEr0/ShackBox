/* SET > Function > Transmit and Max TX Power (Bruce, 2026-12-16): the
 * settings' two bytes to and from tx_guard (drivers/tx_guard.h), which
 * does the checking. These only set values: nothing here keys, or can
 * key, the transmitter. Host-tested (tests/test_tx_enable.c). */
#ifndef TX_ENABLE_H
#define TX_ENABLE_H

#include "settings.h"

/* the saved settings into tx_guard, at start: OFF and 1 % unless the
 * file holds exactly ON and a percentage 1..100 */
void tx_enable_load(const struct settings *s);
/* the menu row Transmit chosen: OFF <-> ON, into tx_guard and @s (the
 * caller saves @s) */
void tx_enable_toggle(struct settings *s);
/* the menu row Max TX Power chosen: the next of 1 2 5 10 25 50 100 %,
 * round, into tx_guard and @s */
void tx_enable_next_max(struct settings *s);
/* the rows' values: "OFF" / "ON"; "1%", or "50% (10% max)" when the
 * build's ceiling is lower */
void tx_enable_text(char *t, int size);
void tx_enable_max_text(char *t, int size);

#endif
