/* The contest page's copy of the log (contest.h's book) and shackbox-modes'
 * contest engine (include/shackbox_contest.h, crates/contest) kept the
 * same (contest_lib.c), and the exports made from both a part at a time:
 * no LVGL, no FreeRTOS, so the host test runs it with the library built
 * for the PC (src/Makefile SBX_MODES_HOST_LIB), or with the simulator's
 * stand-in (sim/fake_contest.c) where there is none.
 *
 * The engine's log is one, in the library, for the GUI task only: the
 * book's contacts are given to it in the book's order, so contact i is
 * the same in both (its outcome, its Cabrillo line). */
#ifndef CONTEST_LIB_H
#define CONTEST_LIB_H

#include <stdint.h>
#include "contest.h"

/* the engine's log emptied, @b's rules and Field Day settings given, and
 * @b's contacts added in order */
void contest_lib_load(const struct contest_book *b);
/* Field Day: our class and the power (the multiplier) to the engine */
void contest_lib_power(const struct contest_book *b);
/* @b's contact @i (its last, as just added) given to the engine: its
 * outcome (sbx_contest_add: bit 0 dupe, bit 1 bad exchange, bit 2 new
 * multiplier, the points from bit 8), below 0 refused */
int contest_lib_add(const struct contest_book *b, int i);
/* the score as the contest counts it (Field Day: points x power + bonus) */
uint32_t contest_lib_score(const struct contest_book *b);

/* The exports: Cabrillo 3.0 (the engine's header, QSO: lines, END-OF-LOG:)
 * then ADIF (contest.c), each a part at a time. */
enum { CONTEST_X_CABRILLO, CONTEST_X_ADIF, CONTEST_X_DONE };
struct contest_export {
    int stage, i, first;
};
void contest_export_start(struct contest_export *x);
/* the next part into @out (@cap bytes, CONTEST_CHUNK): its length; which
 * file it is part of into *@which (0 Cabrillo, 1 ADIF), 1 into *@first if
 * it starts that file. 0: done. -1: @cap too small for a line (nothing
 * made; the export stops). @my_call: CALLSIGN, STATION_CALLSIGN. */
int contest_export_next(struct contest_export *x, const struct contest_book *b, const char *my_call, char *out,
                        int cap, int *which, int *first);

#endif
