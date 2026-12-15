/* A small spectrum of the receive audio (audio_spec.c), for the FT8 page's
 * waterfall: 512 samples, Hann window, a fixed-point FFT (no FPU: it runs
 * in the gui task), the power of each bin in tenths of a dB. At 16 kHz a
 * bin is 31.25 Hz; FT8's 50 Hz signals are two of them wide. */
#ifndef AUDIO_SPEC_H
#define AUDIO_SPEC_H

#include <stdint.h>

#define AUDIO_SPEC_N 512

/* @x: AUDIO_SPEC_N samples; @db10: the first @bins bins (bins <= N/2),
 * each bin's power in tenths of a dB (relative only; silence gives 0) */
void audio_spec(const int16_t *x, int16_t *db10, int bins);

#endif
