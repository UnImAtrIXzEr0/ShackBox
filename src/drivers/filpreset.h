/* The receive filter's preset widths (filpreset.c): what a FIL1..3 slot
 * may be set to in the FILTER popup, per mode, as the 20 / 21 word the
 * SHARC takes (passband.h; docs/ic705/DSP.md "Filter passband"). Our
 * SHARC program designs its low-pass for any width at run time (src/dsp
 * filt.c, 25 Hz .. 0.45 FS cut-off), so any of these is a real filter.
 *
 *   SSB   1.8 2.1 2.4 2.7 3.0 3.6 4.5 kHz   20 word, centred on 1500 Hz,
 *                                           the low edge not under 0 Hz
 *   CW    50 100 250 500 800 1.2k Hz        21 word on the pitch; 1.2k
 *                                           stock's 20 word (pitch + 300)
 *   RTTY  250 350 500 2.4k Hz               21 word on the mark/space
 *                                           centre; 2.4k stock's 20 word
 *   AM    +-1.5 +-3 +-4.5 +-5 +-6 kHz       20 word about the carrier
 *
 * A preset as wide as one of the mode's stock filters is that filter's
 * word, bit for bit, so FIL1..3 left at their stock widths send what they
 * always sent. Widths are kept as the whole passband (AM: both sides,
 * 3.0k .. 12.0k), as the filter chip shows them. FM, WFM and the digital
 * voice modes have no presets. The logic alone, the same on the radio, in
 * the simulator and in the tests (src/tests/test_filpreset.c). */
#ifndef FILPRESET_H
#define FILPRESET_H

#include <stdint.h>

/* the modes with presets: RADIO_LSB .. RADIO_AM (radio.h), the first six */
#define FILP_MODES 6
#define FILP_MAX   7                    /* presets in a mode, at most (SSB's) */

/* the group of presets @mode (RADIO_*) has, or -1 none */
enum { FILP_SSB, FILP_CW, FILP_RTTY, FILP_AM, FILP_GROUPS };
int filp_group(int mode);
/* @mode's presets: how many (0 none), and preset @i's width, Hz (0: no
 * such preset) */
int filp_count(int mode);
int filp_width(int mode, int i);
/* the 20 / 21 word of @mode's preset @i, from @stock (the mode's FIL1..3
 * words, radio.c): one of them if as wide, else made with their flag bits
 * (SSB's sideband) and narrow centre (CW's pitch, RTTY's mark/space
 * centre); 0 if @i is not a preset of @mode */
uint32_t filp_word(int mode, int i, const uint32_t stock[3]);
/* the preset of @mode as wide as @hz, or -1 */
int filp_find(int mode, int hz);

/* A slot's setting as kept (settings.h fil_preset, radio_fil_preset): 0
 * the stock filter, else the preset's index + 1. filp_slot_ok: a value
 * @mode may hold (anything else reads as 0). */
int filp_slot_ok(int mode, int v);

/* "2.4k", "500"; with a PBT shift (Hz, not 0) after it, "2.4k +150",
 * "500 -1200": the filter chip's text. Into @out (@size bytes). */
void filp_text(char *out, int size, int hz, int shift);

#endif
