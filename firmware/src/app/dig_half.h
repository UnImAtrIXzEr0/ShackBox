/* 16 kHz to 8 kHz for the CW and RTTY decoders (dig_half.c): a 43-tap
 * half-band low-pass (Blackman-windowed, Q15), flat to 3.2 kHz, 50 dB down
 * from 4.8 kHz (what folds back lands above 3.2 kHz), then every second
 * sample. Integers only. */
#ifndef DIG_HALF_H
#define DIG_HALF_H

#include <stdint.h>

#define DIG_HALF_LEN 43

struct dig_half {
    int16_t x[2 * DIG_HALF_LEN];        /* each sample twice: the window in one piece */
    int i;
    int odd;
};

void dig_half_reset(struct dig_half *h);
/* one 16 kHz sample in; 1 with an 8 kHz sample in *@out (every second call) */
int dig_half_put(struct dig_half *h, int16_t s, int16_t *out);

#endif
