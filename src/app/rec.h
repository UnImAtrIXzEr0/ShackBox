/* RECORD (rec.c): the receive audio to the card as WAV files, and the
 * list of them. The format and the names: recfile.h.
 *
 * The radio task puts each sample of the DSP's 16 kHz feed in a ring
 * (rec_sample; the feed asked with radio_audio_use RADIO_AUDIO_REC while
 * recording); the remote task, the card's owner, does the rest in its turn
 * (rec_poll, main.c card_poll), as the page asks (rec_ask, any task):
 *
 *   REC_LOOK    \IC-705\REC read: RECORD's files, their lengths from their
 *               headers; then the card's free space counted, a few FAT
 *               sectors a turn
 *   REC_START   \IC-705\REC made if there is none (fat_mkdir), the next
 *               name taken at once as an empty file (so a full folder says
 *               so now, not at the end), then the samples written 64 KB at
 *               a time (fat_stream_add); only once the free space is known
 *   REC_STOP    the rest written, the file named (fat_stream_end) and its
 *               header's lengths put in its first sector
 *   REC_DELETE  one of RECORD's files (RECnnnnn.WAV in \IC-705\REC), not
 *               the one being recorded
 *   rec_save    a recording made of samples already heard (instant
 *               replay, replay.h), at their own rate: the next name taken
 *               as for REC_START, then 64 KB of them written a turn, the
 *               file named at the end; not while recording, nor a
 *               recording while it runs. Its own request, beside the
 *               page's jobs, so a job asked meanwhile does not lose it.
 *
 * A recording stops by itself 1 MB before the card is full, and at 2 GB
 * (18 hours). Nothing else on the card is written or deleted. Until it is
 * stopped a recording is not a file: switching off (rec_flush) ends it;
 * a power cut leaves its name, empty, and lost clusters. */
#ifndef REC_H
#define REC_H

#include <stdint.h>
#include "recfile.h"

enum { REC_NONE, REC_LOOK, REC_START, REC_STOP, REC_DELETE };

#define REC_LIST 64                     /* the newest listed */

struct rec_file {
    char name[13];
    uint32_t bytes;                     /* the file's size */
    uint32_t seconds;                   /* its length */
};

struct rec_status {
    unsigned list_seq;                  /* moves on when the list changes */
    int open;                           /* \IC-705 open (card_open) */
    int looked;                         /* the folder read */
    int recording;
    int saving;                         /* rec_save's file being written */
    char name[13];                      /* recording, or the last one made */
    uint32_t bytes;                     /* its samples' bytes so far */
    uint32_t lost;                      /* samples lost (the card too slow) */
    int counted;                        /* % of the FAT counted; 100: done */
    uint32_t free_kb;                   /* the card's free space, less what has been written */
    int busy;                           /* a job asked or under way */
    int error;                          /* the last job's E_ code, 0 none */
    char note[48];                      /* what the last job came to */
    int n;                              /* files listed */
};

/* rec_save's samples: @take puts up to @max of them into @out and returns
 * how many (0: no more); @done hears how it ended, 0 and the file's name,
 * or an E_ code and "" (nothing kept). Both from the remote task, but for
 * a source replaced before its turn (rec_save), told E_BUSY at once. */
struct rec_source {
    uint32_t rate;
    uint32_t (*take)(void *ctx, int16_t *out, uint32_t max);
    void (*done)(void *ctx, int error, const char *name, uint32_t bytes);
    void *ctx;
};

void rec_sample(int16_t s);             /* the radio task */
/* any task: @job, with @name for REC_DELETE; one asked while one waits
 * replaces it */
void rec_ask(int job, const char *name);
void rec_status(struct rec_status *out);        /* any task */
int rec_list(int i, struct rec_file *out);      /* the @i-th newest: 0, or -1 */
/* any task: a recording of @src's samples (it must stay valid until its
 * done is called); one asked while one waits replaces it, and the one
 * replaced hears E_BUSY */
void rec_save(const struct rec_source *src);
void rec_poll(void);                    /* the remote task */
void rec_flush(void);                   /* switching off: a recording ended */

#endif
