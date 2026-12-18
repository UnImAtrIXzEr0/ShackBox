/* REPEATER.CSV read from the card for the repeater directory (rptdir_file.c,
 * docs/RPTDIR.md). As rpt_file.h: the GUI task asks (rptdir_file_ask, with
 * the position and the filters), the remote task, the card's owner, does
 * the search at its turns (rptdir_file_poll), and the GUI task takes the
 * nearest once rptdir_file_state() is no longer RD_BUSY
 * (rptdir_file_take).
 *
 * The file is read a few sectors a turn (RPTDIR_SECTORS), never whole, so
 * a long list neither fills the memory nor holds the card for long; each
 * line to the library (shackbox_rptdir.h), which keeps the 16 nearest. The
 * job's memory (about 5 KB: the file's sectors' places, a sector, a line,
 * the answer) is taken from the heap when asked and given back when the
 * answer is taken or the page closes. The file is only read. The library
 * is used by the remote task alone; the GUI task reads the copy. */
#ifndef RPTDIR_FILE_H
#define RPTDIR_FILE_H

#include <stdint.h>
#include "rptdir.h"
#include "sd_paths.h"                  /* SDF_REPEATER: REPEATER.CSV in \SHACKBOX\CONFIG */

#define RPTDIR_FILE_MAX (4u * 1024u * 1024u)   /* a bigger file is not read */
#define RPTDIR_LBA_N    512             /* its clusters looked at: 1 MB at 2 KB a cluster, 16 MB at 32 KB */
#define RPTDIR_SECTORS  16              /* read a turn (8 KB) */

enum {
    RD_IDLE,                            /* nothing asked, or the answer taken */
    RD_BUSY,                            /* asked; the remote task's turns */
    RD_DONE,                            /* read: the answer waits (rptdir_file_take) */
    RD_NOFILE,                          /* no REPEATER.CSV */
    RD_EMPTY,                           /* an empty file */
    RD_BIG,                             /* past RPTDIR_FILE_MAX (or more clusters than looked at) */
    RD_NOCARD,                          /* no card, or not ours */
    RD_NOMEM,                           /* no heap for the job */
    RD_NOPOS,                           /* the position was refused */
    RD_ERROR,                           /* the card said no */
};

struct rptdir_ask {
    int32_t lat_e7, lon_e7;             /* where the radio is */
    uint32_t max_km;                    /* 0 any */
    uint32_t band_mask;                 /* SBX_RPT_BAND_*, 0 any */
    int course_deg;                     /* -1 any direction; else ahead within cone_deg */
    int cone_deg;
};

struct rptdir_answer {
    int n;                              /* kept, nearest first */
    struct sbx_rpt r[RPTDIR_N];
    int lines, errors;                  /* the library's counts: lines read, lines it could not read */
    uint32_t bytes;                     /* the file's size */
};

/* the GUI task: 0 asked, -1 a job is already under way (ask again later) */
int rptdir_file_ask(const struct rptdir_ask *a);
int rptdir_file_state(void);
/* once the state is RD_DONE: the answer into @out, the job's memory given
 * back, the state RD_IDLE; -1 if there is none */
int rptdir_file_take(struct rptdir_answer *out);
/* the page closed: a job under way stopped at its next turn, an answer
 * not taken given back */
void rptdir_file_cancel(void);

/* the remote task, between transfers */
void rptdir_file_poll(void);

#endif
