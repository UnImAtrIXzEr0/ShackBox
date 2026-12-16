/* The BBS's monitor (bbs_mon.c), apart from the tasks so the host tests
 * check it: what was heard (each frame's TNC2 line, newest first) and the
 * connect requests addressed to our BBS call, which the BBS would have
 * answered had it been on (it is not: transmit is locked, bbs.h).
 *
 * The library hands over each frame as TNC2 text, without its control
 * byte, so a connect request is told by its shape: addressed to our call
 * and carrying no information. Since we never answer, all a caller can
 * send us is SABM (or SABME) again and again, then perhaps DISC; a UI
 * frame with nothing in it would count too (rare). A caller's tries
 * within BBS_TRY_GAP_S of each other are one request, counted.
 *
 * Also here: our BBS call from My Call and the SSID, the band lock's
 * reason in words, and struct bbs_snap, the copy the page and the web
 * page read. */
#ifndef BBS_MON_H
#define BBS_MON_H

#include <stdint.h>
#include "bbs_msg.h"

#define BBS_CALL      10                /* "N0CALL-15" and its NUL */
#define BBS_HEARD     16                /* lines kept */
#define BBS_LINE      80                /* a line's characters kept */
#define BBS_TRIES     12                /* connect requests kept */
#define BBS_TRY_GAP_S 120               /* a caller's retries within this: one request */
#define BBS_SSID_DEFAULT 1              /* "N0CALL-1": the BBS apart from our own station */

struct bbs_heard {
    uint32_t at_s;                      /* uptime, seconds */
    int16_t utc_min;                    /* UTC minutes of the day; -1 unknown */
    uint8_t to_us;                      /* addressed to our BBS call */
    char line[BBS_LINE + 1];            /* printable ASCII */
};

struct bbs_try {
    uint32_t first_s, last_s;           /* uptime, seconds */
    int16_t utc_min;                    /* of the last try; -1 unknown */
    uint16_t count;                     /* frames */
    uint8_t answer;                     /* the band lock would have let the BBS answer */
    char from[BBS_CALL];
};

struct bbs_mon {
    uint32_t frames;                    /* frames heard */
    uint32_t requests;                  /* connect requests (each counted once) */
    int n_heard, n_tries;
    struct bbs_heard heard[BBS_HEARD];  /* newest first */
    struct bbs_try tries[BBS_TRIES];    /* the latest first */
};

void bbs_mon_init(struct bbs_mon *m);
/* a frame heard: kept, and if it is a connect request to @call (""
 * none: not looked for), counted; @answer: the band lock allows it now.
 * 1 for a connect request, 0 otherwise. @tnc2 is @len bytes, any bytes. */
int bbs_mon_frame(struct bbs_mon *m, const char *tnc2, int len, const char *call, int answer,
                  uint32_t now_s, int utc_min);

/* the BBS's call: My Call's base (up to a '-'), upper case, with @ssid
 * (0: none) into @out (BBS_CALL). 0; -1 My Call empty; -2 not an AX.25
 * call (1..6 letters and digits); @out "" then. */
int bbs_call_make(const char *mycall, int ssid, char *out);
/* @a (@alen bytes) and @b (NUL-ended) the same station: case ignored,
 * "-0" as no SSID */
int bbs_call_same(const char *a, int alen, const char *b);

/* a TNC2 line's sender and destination ("SRC>DST,PATH:info") and how
 * long its information is: 0, or -1 if it is not one */
struct bbs_tnc2 {
    char src[BBS_CALL], dst[BBS_CALL];
    int info_len;
};
int bbs_tnc2_split(const char *t, int len, struct bbs_tnc2 *out);

/* The band lock: the library's default list (open705-modes,
 * crates/bbs/src/policy.rs DEFAULT_ALLOWED, edges included; 0 Hz, not
 * known, never allowed), copied here because linking the library's BBS
 * (o705_bbs_allowed) takes about 35 kB of RAM (its state, 21.7 kB, and
 * code) and APP.BIN had less than that free: change both together. 1 if
 * the BBS may answer on @hz unattended. */
int bbs_band_allowed(uint32_t hz);
/* ... and in words */
enum { BBS_BAND_OK, BBS_BAND_UNKNOWN, BBS_BAND_HF, BBS_BAND_OUTSIDE };
int bbs_band_reason(uint32_t hz, int allowed);
const char *bbs_band_text(int reason);

/* "12:34" for UTC minutes, "" if unknown (< 0); @out 6 bytes */
void bbs_utc_text(char *out, int utc_min);

/* ------------------------------------------------------------ the copy */

struct bbs_head {                       /* a message's header, for lists */
    uint16_t number;
    uint8_t read;
    char from[10], to[10], subject[41];
};

enum { BBS_CARD_WAIT, BBS_CARD_OK, BBS_CARD_NONE, BBS_CARD_ERR };

struct bbs_snap {
    uint32_t seq;                       /* changes with what it holds */
    uint32_t now_s;                     /* uptime when made */
    int16_t utc_min;                    /* -1 unknown */
    uint8_t listening;                  /* the monitor on */
    int8_t call_state;                  /* bbs_call_make's: 0, -1, -2 */
    char call[BBS_CALL];                /* the BBS's call; "" none */
    uint32_t hz;                        /* the dial; 0 unknown */
    uint8_t allowed, band;              /* the band lock: allowed, and BBS_BAND_* */
    struct bbs_mon mon;
    uint8_t card;                       /* BBS_CARD_* */
    int16_t card_err;                   /* the last E_ code, 0 none */
    uint16_t bad_files, dropped;        /* files skipped; files not kept (too many) */
    int n_msgs;
    struct bbs_head head[BBS_MSGS];     /* oldest first */
};

#endif
