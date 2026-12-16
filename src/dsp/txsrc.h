/* The transmit audio's source 4, the ARM's sound (txsrc.c): its fades
   and its state. */

#ifndef TXSRC_H
#define TXSRC_H

#define TXSRC_ARM 4             /* the 7B word's value (main.c) */
#define TXSRC_FADE_N 240        /* the fades, samples (5 ms, raised cosine) */
#define TXSRC_STALE_N 48        /* no sample for this long (1 ms): stopped */
#define TXSRC_DELAY (TXSRC_FADE_N + TXSRC_STALE_N)      /* samples (6 ms) */

/* the states (txsrc_state()) */
#define TXSRC_OFF 0             /* another source is selected */
#define TXSRC_IDLE 1            /* selected, no stream: silence */
#define TXSRC_FADE_IN 2
#define TXSRC_LIVE 3
#define TXSRC_FADE_OUT 4        /* the stream stopped: down to silence */

/* Every frame: @selected, the 7B word is 4; @present, the frame's word
   from the ARM was sound (tag 1), @sample its 16-bit sample. Returns
   the sample to transmit, -1..1, TXSRC_DELAY frames late, faded. */
float txsrc_frame(int selected, int present, int sample);
int txsrc_state(void);

#endif
