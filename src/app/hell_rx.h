/* Hellschreiber receive on the radio (hell_rx.c): the receive audio (the
 * DSP's 16 kHz remote-audio feed, radio_audio_use RADIO_AUDIO_HELL) taken to
 * 8 kHz (its own dig_half) and given to open705-modes' Feld Hell receiver
 * (include/open705_hell.h: columns of 7 grey pixels) or its full-resolution
 * one (open705_hellt.h: 14), in a task of its own, "hell", one over the idle
 * task, made when the page asks (nothing at power-on) and ended when it
 * closes (hell_rx_off: its stack back to the heap). The columns wait in a small queue for the page to draw.
 *
 * The audio is what the speaker gets before its volume: the squelch must be
 * open, the radio in USB or LSB. Receive only: nothing here keys or
 * transmits. */
#ifndef HELL_RX_H
#define HELL_RX_H

#include <stdint.h>

enum { HELL_OFF, HELL_FELD, HELL_TALL };

#define HELL_RATE 8000                  /* the receiver's audio */

void hell_rx_sample(int16_t s);         /* the radio task: a sample of the feed */
/* the gui task: start (or retune) the receiver, @mode HELL_FELD or
 * HELL_TALL, the tone at @tone_hz; the queue emptied */
void hell_rx_start(int mode, int tone_hz);
void hell_rx_off(void);
void hell_rx_slip(void);                /* where a column starts: a pixel on */

/* columns received, oldest first: at most @max, each HELL_ROWS_MAX (14)
 * bytes apart in @out, the first *@rows of them used (7 or 14). Returns
 * how many. */
int hell_rx_cols(uint8_t *out, int max, int *rows);

struct hell_rx_status {
    int mode;                           /* HELL_*, as the task has it */
    int tone;                           /* Hz, as the receiver has it */
    int signal;                         /* the receiver hears a tone over the noise */
    int bad;                            /* the receiver refused the settings */
    int no_mem;                         /* the task not made: not the room in the heap */
    uint32_t lost;                      /* audio dropped: the task fell behind, samples */
    uint32_t cols_lost;                 /* columns dropped (the library's ring, or the page's queue) */
    uint32_t stack_free;                /* the task's stack never used, bytes */
};
void hell_rx_status(struct hell_rx_status *out);
/* the newest @n samples of the 8 kHz audio (n <= 1024), oldest first */
void hell_rx_audio(int16_t *out, int n);

#endif
