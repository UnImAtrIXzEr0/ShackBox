/* Guess the digital mode in a few seconds of audio (shackbox-modes,
 * crates/detect and crates/shackbox-ffi/src/detect_if.rs). Feed 12 kHz signed
 * 16-bit mono SSB audio; every six seconds it gives a guess for the radio
 * to OFFER ("looks like RTTY, 170 Hz shift: switch?"). Never switch or
 * transmit on it unasked. Not tested on a radio or on real audio.
 *
 * Its 262 kB live in the receivers' shared work area (shackbox_rxmode.h):
 * claim SBX_RXMODE_DETECT before pushing audio (a claim starts the six
 * seconds from empty), release it when FT8, FT4, WSPR or VARA is wanted.
 * Without the area sbx_detect_push takes nothing and returns 0. The last
 * answer (sbx_detect_result) is kept outside the area, across a release.
 *
 * Modes: noise, a steady narrow tone, CW, RTTY
 * (170, 200, 425, 850 Hz shift), AFSK 1200 (packet, APRS), Hell, FT8, PSK31, PSK63, SSTV, WSPR. Where the
 * signal is too weak for the rules it says unknown (or noise), not a guess.
 * The confidence is the margin of the rules (0..100), not a probability.
 * Integers and pointers only. */
#ifndef SHACKBOX_DETECT_H
#define SHACKBOX_DETECT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    SBX_DET_NOISE = 0,
    SBX_DET_CARRIER = 1,
    SBX_DET_CW = 2,
    SBX_DET_RTTY = 3,
    SBX_DET_AFSK1200 = 4,
    SBX_DET_HELL = 5,
    SBX_DET_FT8 = 6,
    SBX_DET_UNKNOWN = 7,
    SBX_DET_PSK31 = 8,
    SBX_DET_WSPR = 9,
    SBX_DET_PSK63 = 10,
    SBX_DET_SSTV = 11
};

int  sbx_detect_push(const int16_t *x, int n);   /* 1 when a new answer is ready */
void sbx_detect_reset(void);                     /* start the six seconds over, forget the answer */
/* Returns the mode code, or -1 when there is no answer yet. Pointers may be NULL.
 * shift_hz is the tone spacing for RTTY and AFSK, else 0. */
int  sbx_detect_result(int *confidence, int *freq_hz, int *shift_hz);

#ifdef __cplusplus
}
#endif
#endif
