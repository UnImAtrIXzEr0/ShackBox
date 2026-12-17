/* CW, RTTY and NAVTEX receive on the radio (dig_rx.c): the receive audio
 * (the DSP's 16 kHz remote-audio feed, radio_audio_use) taken to 8 kHz
 * (dig_half.c) and decoded by open705-modes' CW, RTTY or NAVTEX decoder
 * (include/open705_cw.h, open705_rtty.h, open705_navtex.h, linked from
 * libopen705_modes.a) in
 * a task of its own, "dig", one over the idle task, as "ft8", made by a start
 * and ended by DIG_OFF (its stack back to the heap). One mode at a
 * time; the pages ask from the gui task and the task does it.
 *
 * The audio is what the speaker gets before its volume: the squelch must
 * be open. Receive only: nothing here keys or transmits. */
#ifndef DIG_RX_H
#define DIG_RX_H

#include <stdint.h>
#include "open705_navtex.h"

enum { DIG_OFF, DIG_CW, DIG_RTTY, DIG_NAVTEX };

struct dig_rtty_cfg {
    int baud;                           /* o705_rtty's code: 0 45.45, 1 50, 2 75 */
    int mark_hz, shift_hz;              /* audio Hz; space at mark + shift (- if reverse) */
    int reverse, usos;                  /* space below mark; unshift on space */
};

void dig_rx_sample(int16_t s);          /* the radio task: a sample of the feed */
/* the gui task: start (or retune) a decoder; DIG_OFF stops. The text is
 * kept across a retune, cleared when the mode changes. */
void dig_rx_cw(int pitch_hz);
void dig_rx_rtty(const struct dig_rtty_cfg *c);
/* NAVTEX: the audio Hz half-way between the two tones; a change of it
 * keeps the decoder's list of messages already heard (repeats). Each
 * message heard goes to navtex_rx_heard (navtex_rx.h), from the task. */
void dig_rx_navtex(int center_hz);
void dig_rx_off(void);
void dig_rx_clear(void);                /* the text */

struct dig_rx_status {
    int mode;                           /* DIG_*, as the task has it */
    int wpm;                            /* CW: the sender's speed as judged; 0 none */
    int signal;                         /* RTTY: a tone pair over the squelch; NAVTEX: in step (phased) */
    int bad;                            /* RTTY, NAVTEX: the decoder refused the settings */
    int navtex;                         /* NAVTEX: o705_navtex_rx_state()'s bits */
    int afc;                            /* NAVTEX: the AFC's correction, Hz */
    struct o705_navtex_counts counts;   /* NAVTEX: the decoder's counts */
    int no_mem;                         /* the task not made: not the room in the heap */
    uint32_t lost;                      /* audio dropped: the task fell behind, samples */
    uint32_t stack_free;                /* the task's stack never used, bytes */
};
void dig_rx_status(struct dig_rx_status *out);
/* the text: its change count; copied (NUL-terminated) only when it differs
 * from @seen, returns the count */
uint32_t dig_rx_text(char *out, int cap, uint32_t seen);
/* the newest @n samples of the 8 kHz audio (n <= 1024), oldest first */
void dig_rx_audio(int16_t *out, int n);

#endif
