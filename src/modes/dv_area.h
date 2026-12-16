/* The digital voice modes' largest state, one area for them all: the
 * demodulator (receiving) and the vocoder's encoder (transmitting) of
 * each mode (modes.h), some 20 to 60 kB a mode, 230 kB as statics of
 * their own; one area as large as the largest mode's is 60 kB.
 *
 * Only one mode runs at a time: the voc task's link (app/voc_cmd.c) is
 * their only caller, and on a change of mode it calls the new mode's
 * rx_start() before anything else of it, and its tx_start() before the
 * first tx_sample() of each transmission. Those two start their parts of
 * the area from nothing (each init memsets the whole object), so what
 * another mode left there does not matter (tests/dv_area_check.h). A mode
 * keeps nothing in the area from one start to the next. */
#ifndef DV_AREA_H
#define DV_AREA_H

#include "m17_demod.h"
#include "c2enc.h"
#include "dmr_demod.h"
#include "p25_demod.h"
#include "nxdn_core.h"
#include "dstar_demod.h"
#include "ambe.h"
#include "imbe.h"

union dv_area {
    struct { m17_demod demod; struct c2enc enc; } m17;
    struct { dmr_demod demod; ambe_encoder enc; } dmr;
    struct { p25_demod demod; imbe_encoder enc; } p25;
    struct { p25_demod demod; ambe_encoder enc; } ysf;
    struct { nxdn_rx rx; ambe_encoder enc; } nxdn;          /* NXDN48 and NXDN96 */
    struct { dstar_demod demod; ambe_encoder enc; } dstar;
};

extern union dv_area dv_area;           /* dv_area.c */

#endif
