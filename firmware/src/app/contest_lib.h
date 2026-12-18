/* The contest page's copy of the log (contest.h's book) and shackbox-modes'
 * contest engine (include/shackbox_contest.h, crates/contest) kept the
 * same (contest_lib.c), and the exports made from both a part at a time:
 * no LVGL, no FreeRTOS, so the host test runs it with the library built
 * for the PC (src/Makefile SBX_MODES_HOST_LIB), or with the simulator's
 * stand-in (sim/fake_contest.c) where there is none.
 *
 * The engine's log is in memory the page lends it (contest_lib_attach:
 * from the heap while the page is open, about 62 kB, given back when it
 * closes), never the library's static log: only the sbx_contest_*_in
 * functions on that area are used, for the GUI task only. The book's
 * contacts are given to it in the book's order, so contact i is the same
 * in both (its outcome, its Cabrillo line). With no area attached every
 * call here does nothing: adds are refused, the score reads 0. */
#ifndef CONTEST_LIB_H
#define CONTEST_LIB_H

#include <stdint.h>
#include "contest.h"

/* bytes the engine's log needs (sbx_contest_work_size) */
uint32_t contest_lib_size(void);
/* @mem (@len bytes) made the engine's log, empty, Field Day: 0; -1 @mem
 * is NULL, -2 @len too small (nothing attached either way) */
int contest_lib_attach(void *mem, uint32_t len);
/* the area marked unused (sbx_contest_work_done) and let go: it, for the
 * caller to free; 0 if none was attached */
void *contest_lib_detach(void);
/* the attached area, for the sbx_contest_*_in calls; 0 none */
void *contest_lib_work(void);

/* the engine's log emptied, @b's rules and Field Day settings given, and
 * @b's contacts added in order */
void contest_lib_load(const struct contest_book *b);
/* Field Day: our class and the power (the multiplier) to the engine */
void contest_lib_power(const struct contest_book *b);
/* @b's contact @i (its last, as just added) given to the engine: its
 * outcome (sbx_contest_add_in: bit 0 dupe, bit 1 bad exchange, bit 2 new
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
