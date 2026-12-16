/* A DTMF receiver (dtmf_det.c): the eight tones found with the Goertzel
 * algorithm in integers, on 8 kHz audio (the 16 kHz feed halved by
 * dig_half.c). Pure C, no floats, no libm.
 *
 * Blocks of DTMF_DET_N = 205 samples (25.6 ms, 39 Hz a bin), two banks
 * half a block apart, so a block ends every 12.8 ms. A block holds a digit
 * when all of these hold:
 *
 *   - its level: the mean square at least DTMF_DET_MIN_MS (about -50 dBFS);
 *   - the strongest row tone and the strongest column tone each at least
 *     6 dB over the others of its group;
 *   - the twist: the column tone at most 8 dB over the row tone, the row
 *     tone at most 6 dB over the column tone (a radio path's pre- and
 *     de-emphasis go either way);
 *   - the two tones carry most of the block's energy, at least 60 % of
 *     what a clean pair gives (talk-off: a voice spreads its energy over
 *     many harmonics, noise over all; other tones take their share).
 *
 * A digit is given once, when DTMF_DET_ON blocks in a row hold it (a tone
 * of about 40 ms or more), and again only after a quiet block (under the
 * level: a gap of about 40 ms or more), DTMF_DET_OFF blocks in a row
 * without it (a gap filled with noise), or a different digit. A drop-out
 * shorter than a block (10 ms, the phase jumping) leaves it one digit.
 *
 * Tones within about 1 % are found (a handheld's are much closer: crystal
 * made, and FM keeps an audio tone's frequency). A block's bins are 39 Hz
 * wide, so the standard's 1.5 % to accept and 3.5 % to refuse are not met
 * at both ends: 1.5 % off at 1633 Hz may be refused, 3.5 % off at 697 Hz
 * may be taken. */
#ifndef DTMF_DET_H
#define DTMF_DET_H

#include <stdint.h>

#define DTMF_DET_RATE   8000
#define DTMF_DET_N      205             /* samples a block */
#define DTMF_DET_ON     2               /* blocks in a row for a digit */
#define DTMF_DET_OFF    3               /* blocks in a row without it: released (or one quiet) */
#define DTMF_DET_MIN_MS 10000           /* mean square: RMS 100 of 32768 */

struct dtmf_goertzel {
    int32_t s1[8], s2[8];
    int64_t energy;                     /* the sum of the squares */
    int n;                              /* samples in this block; < 0: still to skip */
};

struct dtmf_det {
    struct dtmf_goertzel g[2];          /* two banks, half a block apart */
    int cand, cand_n;                   /* the digit the last blocks held, how many in a row */
    int down;                           /* the digit given and not yet released; 0 none */
    int off_n;                          /* blocks in a row without @down */
    int last;                           /* the last block's digit, 0 none (for a display) */
};

void dtmf_det_init(struct dtmf_det *d);
/* one 8 kHz sample: a digit ('0'-'9', 'A'-'D', '*', '#') when one is
 * newly heard, else 0 */
int dtmf_det_put(struct dtmf_det *d, int16_t x);
/* a block's verdict: @pw the eight tones' powers (697, 770, 852, 941,
 * 1209, 1336, 1477, 1633 Hz), @energy its sum of squares over @n
 * samples: the digit, or 0 */
int dtmf_det_block(const int64_t pw[8], int64_t energy, int n);

#endif
