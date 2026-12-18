/* The one place where ShackBox's ARM knows what Open705's FPGA design
 * (VA3BPF's, fpga/; docs/fpga/PLAN.md) wants to be told and what it sends
 * back: the words that are its own, the 00 word's transmit bit, the
 * numbers of its band scope, and the marks of its test designs' streams.
 * ShackBox does not change that design: it takes his builds as they come
 * (docs/fpga/SHACKBOX.md), and when a build changes a word, this module
 * and its test (tests/test_fpga_link.c: every word, bit for bit) are what
 * changes. No other ARM source spells one of these words or numbers:
 * tools/test_fpga_link.py checks that with every test run.
 *
 * Nothing here touches the hardware: the functions make words, and the
 * radio's driver sends them (drivers/radio.c's cmd(), over RSPI3 to the
 * SHARC, the line his FPGA listens on too: fpga/rtl/rspi_word.sv).
 *
 * Which file is his design, and whether the radio starts on it, is
 * app/fpga_choice.h's and app/dsp_files.h's (fs/sd_paths.h has the name);
 * configuring an FPGA from a file is drivers/dsp.c's and fpga_test.c's,
 * the same for any design. */
#ifndef FPGA_LINK_H
#define FPGA_LINK_H

#include <stdint.h>

/* 1: Open705's FPGA design runs (app/main.c at the start; the console's
 * "fpga sharc" / "fpga stock", remote/dsp_cmd.c), 0: stock's. Set before
 * radio_restart(), which then tells the SHARC (fpga_link_formats). */
extern int radio_fpga_ours;

/* The 1A word: tells our SHARC program that Open705's FPGA runs, so the
 * receiver's and the scope's samples come in its formats (src/dsp/main.c) */
uint32_t fpga_link_formats(void);

/* The 00 word, stock's: @rest its other bits as they are. Bit 23 is
 * "transmit": his design's transmitter runs while the last 00 word had it
 * (fpga/rtl/trx.sv), as stock's does. @tx 1 sets it. */
#define FPGA_LINK_TX 0x00800000u
uint32_t fpga_link_word00(int tx, uint32_t rest);

/* His band scope (fpga/rtl/scope_set.sv; the SHARC takes 18 and 19 too,
 * src/dsp/scope.c), words of Open705's own:
 *   16/17 hhhhhh  the window's centre as the ADC sees it, Hz, 25 bits
 *   18 ss RRRR    the decimation R: samples at 64.512 MHz / R, R chosen so
 *                 the span is at most 1 / 1.25 of that; ss the bits the
 *                 CIC drops, the top bit of R^4 less 6 (fpga/model/scope.py)
 *   19 nnnnnn     the span, 100 Hz
 * The ADC sees a station below 25 MHz where it is; from 25 MHz up at
 * 25 170 192 Hz + its part below 1 MHz (the sub-CPU's FP word, DSP.md),
 * which the window follows. */
#define FPGA_LINK_TOP_HZ 32256000u      /* what the ADC sees: 0 .. 64.512 MHz / 2 */
#define FPGA_LINK_MIX_HZ 25000000u      /* from here up the front end mixes down */

/* @hz as the ADC sees it, with the radio tuned to @tuned */
uint32_t fpga_link_adc_hz(uint32_t hz, uint32_t tuned);
/* the 16 (or 17) word for a window centred on @centre */
uint32_t fpga_link_scope_centre(uint32_t centre, uint32_t tuned);
/* the 18 word to @w[0] and the 19 word to @w[1], for a span of @khz */
void fpga_link_scope_rate(int khz, uint32_t w[2]);
/* The scope sees what the ADC sees, 0 .. 32.256 MHz: a window of @span Hz
 * (not 0) centred on @c that reaches past either end is pushed back in
 * whole; returns its centre then. @hz: the tuned frequency. */
uint32_t fpga_link_scope_clamp(uint32_t c, uint32_t hz, uint32_t span);
/* the widest span, kHz: all the ADC sees */
int fpga_link_scope_max_khz(void);

/* His test designs' streams, as our SHARC program copies them to the ARM
 * (the console's "fpga read", "fpga check" and "fpga snap") */
#define FPGA_LINK_ID_LISTEN   0x4C530002u       /* fpga/rtl/listen.sv's word */
#define FPGA_LINK_ID_PATTERNS 0x4C530500u       /* fpga/rtl/patterns.sv's SPORT4A slot 1 */
#define FPGA_LINK_SNAP_FIRST  0x5Au             /* fpga/rtl/adc_snap.sv: a burst's first word's top byte */
#define FPGA_LINK_SNAP_NEXT   0x5Bu             /*   and the others' */

#endif
