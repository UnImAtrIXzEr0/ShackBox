/* FT4 receive for Open705 (shackbox-modes, crates/ft8/src/ft4.rs and
 * crates/shackbox-ffi/src/ft4_if.rs). Receive only. As FT8's
 * (open705_ft8.h) with 7.5 s cycles: feed 12 kHz signed 16-bit mono audio
 * from the start of each cycle (UTC seconds 0, 7.5, 15, ...); a moment
 * after the cycle ends call finish and read the messages, in FT8's
 * struct o705_ft8_spot (dt against 0.5 s into the cycle).
 *
 * The receiver (370 kB) is in the receivers' shared work area:
 * o705_rxmode_claim(O705_RXMODE_FT4) first (open705_rxmode.h); without it
 * start and finish return -1. A cycle's decode costs about 0.4-0.5 of an
 * FT8 slot's on a PC (60 candidates a round, FT8 120); not measured on the
 * ARM. Written from the QEX 2020 description and tested on synthesised
 * signals only: never checked against a real FT4 transmission. */
#ifndef OPEN705_FT4_H
#define OPEN705_FT4_H

#include <stdint.h>
#include "open705_ft8.h"

#ifdef __cplusplus
extern "C" {
#endif

#define O705_FT4_MAX_SPOTS O705_FT8_MAX_SPOTS

int      o705_ft4_start(void);                           /* at the start of a 7.5 s cycle: 0, -1 area not held */
void     o705_ft4_push(const int16_t *samples, uint32_t n);
uint32_t o705_ft4_ms(void);                              /* audio taken so far, rounded down to 12 ms */
int      o705_ft4_finish(void);                          /* number of messages, all rounds; -1 area not held */
int      o705_ft4_finish_fast(void);                     /* one round. Call this or finish, once per cycle */
int      o705_ft4_spot(int i, struct o705_ft8_spot *out);   /* 0, or -1 */

#ifdef __cplusplus
}
#endif
#endif
