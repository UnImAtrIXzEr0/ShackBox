/* Instant replay's store (replay_buf.c), without the radio or the RTOS, so
 * the host tests run it (tests/test_replay.c): the last seconds of the
 * receive audio, kept small.
 *
 * The audio comes at 16 kHz (the DSP's feed, radio_audio_use). It is
 * low-passed and taken to 8 kHz (REPLAY_RATE: a 48-tap FIR, flat to 2.5
 * kHz, -6 dB at 3.4 kHz, -32 dB at 4 kHz and -80 dB or more above 4.4
 * kHz: the receive filters are narrower than that anyway), then IMA ADPCM
 * coded: 4 bits a sample, 4000 bytes a second. 30 s is 120 KB, where 16-bit
 * samples at 16 kHz would be 960 KB.
 *
 * The coded audio is in blocks of REPLAY_BLOCK bytes laid out as a WAVE
 * IMA ADPCM block (Microsoft's, format 0x11, mono): the first sample and
 * the step index in a 4-byte header, then 504 samples, two a byte, the
 * earlier in the low nibble: REPLAY_BLOCK_SAMPLES (505, 63 ms) a block.
 * Each block decodes on its own, so a ring of them can be read from any
 * block. A block is numbered as it is finished (1, 2, ...); seq[] holds
 * each slot's number, 0 while it is being written. A reader in another
 * task takes a block only if its number is the one it wants before and
 * after the copy (a sequence lock): a block the writer has started over is
 * never decoded half old, half new.
 *
 * The ring holds the length asked for, REPLAY_GUARD blocks more and the one
 * being written: a reader starts REPLAY_GUARD blocks after the oldest, and
 * as the writer moves on at the rate the audio comes, a reader at least as
 * fast (playback; a save to the card is faster) stays that far ahead of it.
 *
 * replay_up6() takes 8 kHz to the 48 kHz the DSP plays (drivers/play_tx.h):
 * the polyphase interpolator of vocoder/voc_up6.c (6 phases of 12 taps, a
 * 72-tap windowed sinc at 3.6 kHz, Blackman), in integers (Q15), so a task
 * without the VFP may run it. */
#ifndef REPLAY_BUF_H
#define REPLAY_BUF_H

#include <stdint.h>

#define REPLAY_IN_RATE        16000     /* the feed */
#define REPLAY_RATE           8000      /* what is kept */
#define REPLAY_BLOCK          256       /* bytes a block */
#define REPLAY_BLOCK_SAMPLES  (1 + (REPLAY_BLOCK - 4) * 2)     /* 505 */
#define REPLAY_GUARD          2         /* blocks between the writer and a reader */
#define REPLAY_DEC_TAPS       48        /* 16 kHz to 8 kHz */
#define REPLAY_UP             6         /* 8 kHz to 48 kHz */
#define REPLAY_UP_TAPS        12

/* the IMA ADPCM coder's state: the predicted sample and the step's index */
struct replay_adpcm {
    int pred;
    int index;
};

/* the 4-bit code for @s, @st moved on (the IMA's encoder) */
int replay_adpcm_encode(struct replay_adpcm *st, int s);
/* the sample @code stands for, @st moved on (the IMA's decoder) */
int replay_adpcm_decode(struct replay_adpcm *st, int code);
/* a block (@n samples, at most REPLAY_BLOCK_SAMPLES) coded into @out
 * (REPLAY_BLOCK bytes; the nibbles past @n are 0), starting from step
 * index @index; the index it ends on */
int replay_block_encode(const int16_t *in, int n, int index, uint8_t *out);
/* a block decoded: REPLAY_BLOCK_SAMPLES into @out; 0, or -1 if its header
 * is not one (an index past 88, the reserved byte not 0) */
int replay_block_decode(const uint8_t *in, int16_t *out);

/* 16 kHz to 8 kHz: the last REPLAY_DEC_TAPS inputs */
struct replay_dec {
    int16_t x[REPLAY_DEC_TAPS];
    int at;                             /* where the next input goes */
    int odd;                            /* an input since the last output */
};
/* one 16 kHz sample in; 1 and an 8 kHz sample in @out every second call */
int replay_dec_put(struct replay_dec *d, int16_t s, int16_t *out);

/* 8 kHz to 48 kHz */
struct replay_up {
    int16_t x[REPLAY_UP_TAPS];          /* the last inputs, the newest first */
};
/* @n inputs to REPLAY_UP @n outputs */
void replay_up6(struct replay_up *u, const int16_t *in, int n, int16_t *out);

struct replay_ring {
    uint8_t *blocks;                    /* n blocks of REPLAY_BLOCK bytes */
    volatile uint32_t *seq;             /* each slot's block number; 0 being written */
    uint32_t n;                         /* slots */
    uint32_t keep;                      /* blocks a replay plays: the length asked */
    volatile uint32_t done;             /* blocks finished, ever: the newest's number */
    uint32_t fill;                      /* samples in the block being written */
    struct replay_adpcm st;
    struct replay_dec dec;
};

/* the blocks for @seconds; the bytes the ring takes for them (its blocks
 * and seq[], not the struct) */
uint32_t replay_ring_blocks(uint32_t seconds);
uint32_t replay_ring_bytes(uint32_t seconds);
/* @r over @mem (replay_ring_bytes(@seconds) of it, 4-aligned), empty */
void replay_ring_init(struct replay_ring *r, void *mem, uint32_t seconds);
/* the writer: a 16 kHz sample (replay_ring_put8k: one already at 8 kHz) */
void replay_ring_put(struct replay_ring *r, int16_t s);
void replay_ring_put8k(struct replay_ring *r, int16_t s);
/* what a replay asked now would play: blocks @first .. @last (numbers);
 * how many (0: nothing heard yet) */
uint32_t replay_ring_snap(const struct replay_ring *r, uint32_t *first, uint32_t *last);
/* block number @no decoded into @out (REPLAY_BLOCK_SAMPLES): 0, or -1 if
 * it is no longer (or not yet) in the ring. Any task. */
int replay_ring_read(const struct replay_ring *r, uint32_t no, int16_t *out);

#endif
