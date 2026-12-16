/* Receive-only VARA HF monitor for Shackbox (shackbox-modes, crates/vara and
 * crates/shackbox-ffi/src/vara_rx_if.rs; docs/VARA_RX.md). Nothing here
 * transmits or connects.
 *
 * Feed 12 kHz signed 16-bit mono receive audio (upper sideband, the VARA
 * signal centred on 1500 Hz). Tone-shift bursts are reported at once
 * (detect only). Call sbx_vara_rx_work() from a low-priority task to decode
 * kept frames, or, until the seeds are known, to advance the search for
 * VARA's two seeds; leave it uncalled for detect only. Save the seeds once
 * learned (sbx_vara_rx_seeds_save, an SBX_VARA_SEEDS_BYTES file on the SD
 * card) and load them after a restart, so the search is not repeated.
 *
 * Decodes the 500 Hz tone-shift levels 1, 2 and 3 (CQ, beacons, the start
 * of a connection) and the callsign frame after a CQ. Not the PSK/OFDM
 * levels, wider tone shift, control frames or compressed text.
 *
 * The monitor (about 235 kB) is in the receivers' shared work area:
 * sbx_rxmode_claim(SBX_RXMODE_VARA) first (shackbox_rxmode.h); without it
 * the functions return -1 or do nothing. Integers and pointers only; one
 * task. Not tested on a radio. */
#ifndef SHACKBOX_VARA_RX_H
#define SHACKBOX_VARA_RX_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SBX_VARA_EV_BURST          1   /* a tone-shift burst was heard */
#define SBX_VARA_EV_FRAME          2   /* a frame was decoded */
#define SBX_VARA_EV_SEEDS          3   /* the seeds were learned: save them */
#define SBX_VARA_EV_SEARCH_FAILED  4   /* the kept audio did not give the seeds; more will be tried */

#define SBX_VARA_GUESS_UNKNOWN     0   /* a burst's length suggests: */
#define SBX_VARA_GUESS_LEVEL1      1
#define SBX_VARA_GUESS_LEVEL2OR3   2
#define SBX_VARA_GUESS_CALLSIGN    3
#define SBX_VARA_GUESS_CONTROL     4

#define SBX_VARA_F_CHECKSUM_OK     1
#define SBX_VARA_F_FULL            2   /* the payload fills the frame */
#define SBX_VARA_F_COMPRESSED      4   /* text-compressed payload (shown raw) */
#define SBX_VARA_F_CALLSIGN        8   /* the frame after a CQ: call is the caller */
#define SBX_VARA_F_HEADER         16   /* a connection's first frame: call is the caller */

#define SBX_VARA_SEEDS_BYTES      18

struct sbx_vara_event {
    uint8_t  kind;          /* SBX_VARA_EV_* */
    uint8_t  level;         /* frame: 500 Hz table row, 1 2 3, or 15 for a callsign frame */
    uint8_t  guess;         /* burst: SBX_VARA_GUESS_* */
    uint8_t  tones;         /* burst: distinct tone bins used */
    uint8_t  pilots;        /* frame: pilots that lined up, of 24 */
    uint8_t  flags;         /* frame: SBX_VARA_F_* */
    uint8_t  len;           /* frame: bytes in bytes[], checksum included */
    uint8_t  payload_at;    /* frame: the payload is bytes[payload_at..+payload_len] */
    uint8_t  payload_len;
    uint8_t  pad;
    int16_t  offset_dhz;    /* tuning offset from 1500 Hz, tenths of a hertz */
    uint32_t at_ms;         /* start, ms of audio since sbx_vara_rx_start */
    uint32_t dur_ms;        /* burst: length */
    uint32_t table_seed;    /* seeds */
    uint32_t white_seed;
    uint8_t  bytes[40];     /* frame: the decoded bytes */
    char     call[12];      /* frame: caller (see flags), NUL-terminated */
    char     text[48];      /* frame: payload as text, '.' for unprintable, NUL-terminated */
};

struct sbx_vara_status {
    uint8_t  have_seeds;    /* 1 decoding, 0 still learning the seeds */
    uint8_t  phase;         /* seed search: 0 idle, 1 table states, 2 decoding kept frames,
                               3 whitening states, 4 checking, 5 done */
    uint8_t  level;         /* level being searched, 1 to 3 */
    uint8_t  best_pilots;   /* best pilot agreement so far, of 24 */
    uint16_t progress;      /* through the phase, 0 to 1000 */
    uint16_t pad;
    uint32_t bursts;
    uint32_t kept;          /* stretches of audio kept to decode or learn from */
    uint32_t frames;
    uint32_t dropped;       /* stretches lost: all slots busy */
    uint32_t undecoded;     /* kept stretches that gave no frame */
    uint32_t events_lost;   /* not read in time */
    uint32_t seconds;       /* of audio since start */
};

int  sbx_vara_rx_start(void);                                   /* 0; -1 area not held. Forgets the seeds too */
void sbx_vara_rx_push(const int16_t *samples, uint32_t n);      /* cheap: detection only */
int  sbx_vara_rx_work(uint32_t budget);                         /* 1 more to do, 0 idle, -1 area not held */
void sbx_vara_rx_flush(void);                                   /* the audio stopped: keep a burst under way */
int  sbx_vara_rx_next_event(struct sbx_vara_event *out);        /* 1 one written, 0 none, -1 */
int  sbx_vara_rx_status(struct sbx_vara_status *out);           /* 0, -1 */
int  sbx_vara_rx_seeds_save(uint8_t *buf, uint32_t cap);        /* bytes written, 0 not known yet, -1 */
int  sbx_vara_rx_seeds_load(const uint8_t *buf, uint32_t len);  /* 0, -1 bad or other format: learn again */
void sbx_vara_rx_forget_seeds(void);                            /* learn them again (a VARA update) */

#ifdef __cplusplus
}
#endif
#endif
