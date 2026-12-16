/* RECORD's files and its audio buffer (recfile.c), without the card or
 * the radio, so the host tests run it (tests/test_recfile.c).
 *
 * A recording is \IC-705\REC\RECnnnnn.WAV (nnnnn 00001..99999, the next
 * after the highest there): RIFF WAVE, PCM, mono, 16 bits, REC_RATE Hz,
 * the 44-byte header then the samples. Only files named so, in that
 * folder, are RECORD's: the page lists, and may delete, those alone. */
#ifndef RECFILE_H
#define RECFILE_H

#include <stdint.h>

#define REC_RATE    16000               /* the DSP's receive-audio feed */
#define REC_HEADER  44
#define REC_DIR     "REC"
#define REC_MAX_NO  99999

/* the WAV header for @data_bytes of samples at @rate into @h (REC_HEADER) */
void rec_wav_header(uint8_t *h, uint32_t rate, uint32_t data_bytes);
/* @h (@n bytes, a file's start) as such a header: 0 and its rate and
 * data's length, or -1 if it is not one (not PCM, mono, 16 bits; the
 * "data" chunk not at 36) */
int rec_wav_check(const uint8_t *h, int n, uint32_t *rate, uint32_t *data_bytes);

/* @name's number if it is "RECnnnnn.WAV" (any case), else -1 */
int rec_number(const char *name);
/* "RECnnnnn.WAV" for @n into @out (13 bytes) */
void rec_name(char *out, int n);
/* @data_bytes of mono 16-bit samples at @rate, whole seconds */
uint32_t rec_seconds(uint32_t data_bytes, uint32_t rate);
/* @s seconds as "0:05", "12:34", "1:02:03" */
void rec_time(char *t, int size, uint32_t s);
/* a directory entry's date (@year 1980..2107) and time (seconds in twos) */
uint16_t rec_fat_date(int year, int month, int day);
uint16_t rec_fat_time(int hh, int mm, int ss);

/* The samples between the radio task (rec_ring_put, one writer) and the
 * card's task (rec_ring_take). @n a power of two. A writer more than @n
 * ahead overwrites: the oldest are lost, and counted. */
struct rec_ring {
    int16_t *buf;
    uint32_t n;
    volatile uint32_t wr;               /* samples put, ever */
    uint32_t rd;                        /* samples taken or lost */
    uint32_t lost;
};
void rec_ring_put(struct rec_ring *r, int16_t s);
void rec_ring_skip(struct rec_ring *r); /* all there is dropped: taking starts from now */
uint32_t rec_ring_count(struct rec_ring *r);    /* waiting, at most @n */
/* the oldest waiting, at most @max, into @out; how many */
uint32_t rec_ring_take(struct rec_ring *r, int16_t *out, uint32_t max);

#endif
