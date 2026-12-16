/* Guess the digital mode in a few seconds of audio (open705-modes,
 * crates/detect and crates/open705-ffi/src/detect_if.rs). Feed 12 kHz signed
 * 16-bit mono SSB audio; every six seconds it gives a guess for the radio
 * to OFFER ("looks like RTTY, 170 Hz shift: switch?"). Never switch or
 * transmit on it unasked. Not tested on a radio or on real audio.
 *
 * Its 262 kB live in the receivers' shared work area (open705_rxmode.h):
 * claim O705_RXMODE_DETECT before pushing audio (a claim starts the six
 * seconds from empty), release it when FT8, FT4 or WSPR is wanted. Without
 * the area o705_detect_push takes nothing and returns 0. The last answer
 * (o705_detect_result) is kept outside the area, across a release.
 *
 * Modes: noise, a steady narrow tone, CW, RTTY
 * (170, 200, 425, 850 Hz shift), AFSK 1200 (packet, APRS), Hell, FT8, PSK31, PSK63, SSTV, WSPR. Where the
 * signal is too weak for the rules it says unknown (or noise), not a guess.
 * The confidence is the margin of the rules (0..100), not a probability.
 * Integers and pointers only. */
#ifndef OPEN705_DETECT_H
#define OPEN705_DETECT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    O705_DET_NOISE = 0,
    O705_DET_CARRIER = 1,
    O705_DET_CW = 2,
    O705_DET_RTTY = 3,
    O705_DET_AFSK1200 = 4,
    O705_DET_HELL = 5,
    O705_DET_FT8 = 6,
    O705_DET_UNKNOWN = 7,
    O705_DET_PSK31 = 8,
    O705_DET_WSPR = 9,
    O705_DET_PSK63 = 10,
    O705_DET_SSTV = 11
};

int  o705_detect_push(const int16_t *x, int n);   /* 1 when a new answer is ready */
void o705_detect_reset(void);                     /* start the six seconds over, forget the answer */
/* Returns the mode code, or -1 when there is no answer yet. Pointers may be NULL.
 * shift_hz is the tone spacing for RTTY and AFSK, else 0. */
int  o705_detect_result(int *confidence, int *freq_hz, int *shift_hz);

#ifdef __cplusplus
}
#endif
#endif
