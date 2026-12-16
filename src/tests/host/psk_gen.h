/* A PSK31 / PSK63 signal for the host tests and the screen simulator
 * (psk_gen.c), written from G3PLX's description of the mode (RadCom Dec
 * 1998 / Jan 1999; the ARRL's "PSK31 Spec"): differential BPSK, 0 a phase
 * reversal and 1 none, each symbol a raised-cosine pulse two symbols long
 * (so a reversal passes through zero along a cosine), Varicode with "00"
 * between characters. @text over and over, @idle reversals before each
 * time. Not in the radio's program: the radio receives only. */
#ifndef PSK_GEN_H
#define PSK_GEN_H

#include <stdint.h>

struct psk_gen {
    double rate, baud, freq, amp, ph, u, drift;
    double a, b;                        /* this symbol's sign and the next's */
    const char *text;
    int at, idle, left;                 /* the text's next character; idle bits still to send */
    uint16_t code;                      /* the character's bits not yet sent (from the top) */
    int nbits, gap;                     /* .. how many; the gap's zeros still to send */
};

void psk_gen_init(struct psk_gen *g, int rate, double baud, double freq, double amp, const char *text,
                  int idle);
double psk_gen_next(struct psk_gen *g);   /* one sample, -amp .. amp */

#endif
