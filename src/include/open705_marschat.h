/* MarsChat receive for Open705 (open705-modes, crates/marschat and
 * crates/open705-ffi/src/marschat_if.rs). MarsChat (M0NKA's mcHF) is a
 * slow text chat sent as an ordinary WSPR transmission with other contents
 * in its 50 bits; the WSPR receiver (open705_wsprrx.h) hands its frames
 * over: after o705_wsprrx_finish, give each o705_wsprrx_mc_frame to
 * o705_marschat_heard with the slot's start, then call o705_marschat_slot_end.
 * Messages are put together across slots, per station (a station is a
 * frequency and a half of the slots: frames carry no callsign).
 * Receive only. Not tested on a radio or against an mcHF. One task; the
 * caller keeps the screen's reads apart from the decoder's writes.
 * Integers and pointers only. */
#ifndef OPEN705_MARSCHAT_H
#define OPEN705_MARSCHAT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define O705_MARSCHAT_MESSAGES 16
#define O705_MARSCHAT_STATIONS 8

/* o705_marschat_msg.what */
#define O705_MARSCHAT_TEXT      0
#define O705_MARSCHAT_ENCRYPTED 1        /* not readable (and not allowed on amateur bands) */
#define O705_MARSCHAT_CONTROL   2        /* a control frame, described ("PING 123") */
/* o705_marschat_msg.flags */
#define O705_MARSCHAT_DONE      1        /* its last fragment heard */
#define O705_MARSCHAT_CYRILLIC  2        /* the sender asked for Cyrillic letters */
#define O705_MARSCHAT_CUT       4        /* longer than the text kept */
/* o705_marschat_station.flags */
#define O705_MARSCHAT_ACTIVE    1        /* heard in the last 20 minutes */
#define O705_MARSCHAT_CHAT      2        /* sends chat frames, not only beacons */
#define O705_MARSCHAT_REPORT    4        /* rep_* hold its last signal report */
#define O705_MARSCHAT_ACKED     8        /* acked holds a sequence number */

struct o705_marschat_msg {
    uint32_t id;            /* counts up from 1 */
    uint32_t first_s;       /* its first and newest frames' slots, UTC s of the day */
    uint32_t last_s;
    int32_t  freq_dhz;      /* audio Hz * 10 of the lowest tone */
    int16_t  snr_db;        /* newest frame, in 2500 Hz */
    uint8_t  station;       /* the station's label */
    uint8_t  what;          /* O705_MARSCHAT_TEXT ... */
    uint8_t  frames;        /* frames heard (repeats not counted) */
    uint8_t  lost;          /* frames lost inside it: each shown as "_____" */
    uint8_t  flags;         /* O705_MARSCHAT_DONE ... */
    uint8_t  pad;
    char     text[100];     /* UTF-8, NUL-terminated. Punctuation and the
                               phrase table are not decoded yet: "{38}", "{P2}" */
};

struct o705_marschat_station {
    uint8_t  label;         /* 1..255, in the order first heard */
    uint8_t  halves;        /* the slots it sends in: 1 even, 2 odd, 3 both */
    uint8_t  flags;         /* O705_MARSCHAT_ACTIVE ... */
    uint8_t  acked;         /* the other side's frame it last acknowledged */
    int32_t  freq_dhz;
    uint32_t first_s;
    uint32_t last_s;
    uint32_t frames;        /* repeats included */
    int16_t  snr_db;
    int16_t  dt_ds;
    int8_t   rep_snr_db;    /* its last report of the other side: SNR, */
    uint8_t  rep_dt_qs;     /* time offset in quarter seconds, */
    int8_t   rep_drift;     /* drift (as sent less 32; unit unclear) */
    uint8_t  pad;
};

void     o705_marschat_reset(void);
void     o705_marschat_show_cyrillic(int on);    /* 1 (default) Cyrillic letters, 0 the Latin ones sent */
/* @bits: 7 bytes, the first bit sent the top of bits[0]: 1 MarsChat,
 * 2 a later version (dropped), 0 not MarsChat */
int      o705_marschat_classify(const uint8_t *bits);
/* a frame heard in the slot starting @slot_s (UTC s of the day): the
 * station's label, or 0 not a version 1 frame (nothing kept) */
int      o705_marschat_heard(const uint8_t *bits, int32_t freq_dhz, int16_t snr_db, int16_t dt_ds, uint32_t slot_s);
void     o705_marschat_slot_end(uint32_t slot_s);
uint32_t o705_marschat_changes(void);           /* goes up when anything shown changes */
int      o705_marschat_count(void);
int      o705_marschat_msg(int i, struct o705_marschat_msg *out);          /* newest first: 0, or -1 */
int      o705_marschat_station(int i, struct o705_marschat_station *out);  /* place 0..7: 0, or -1 empty */

#ifdef __cplusplus
}
#endif
#endif
