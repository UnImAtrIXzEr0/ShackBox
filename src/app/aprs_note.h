/* APRS notices (aprs_note.c, docs/APRS.md "Notices"): what the APRS page
 * points out from the frames heard, never acted on by itself:
 *   - a frequency in a beacon, object, status or QSY message (the
 *     library's sbx_aprs_freq, WB4APR's frequency spec): offered as QSY on
 *     the page; the radio is tuned only when the operator touches it, by
 *     radio_request(), receive tuning only;
 *   - a message to my call (SET > My Station's call): shown; never
 *     acknowledged or answered (nothing on the APRS page transmits);
 *   - a station heard with a position within APRS_NOTE_NEAR_M of the GPS.
 * The same one again (the same station and frequency, message or nearness)
 * is not repeated for APRS_NOTE_AGAIN_S.
 *
 * The aprs task owns the memory (about 1.2 KB from the heap while the APRS
 * page is open: aprs_note_begin/end) and is the only task that calls the
 * library here. aprs_note_frame runs inside the library's frame callback:
 * it only copies the frame. Any task reads the newest notice. */
#ifndef APRS_NOTE_H
#define APRS_NOTE_H

#include <stdint.h>
#include "aprs_view.h"

#define APRS_NOTE_LINE    256           /* a frame's TNC2 text kept (longer: cut) */
#define APRS_NOTE_TEXT    68            /* a message's text (APRS: 67 at most) */
#define APRS_NOTE_NEAR_M  5000          /* "nearby" */
#define APRS_NOTE_AGAIN_S 1800          /* the same notice not again within this */
#define APRS_NOTE_SEEN    16            /* notices remembered for that */

enum { AN_NONE, AN_FREQ, AN_MSG, AN_NEAR };

struct aprs_notice {
    uint32_t seq;                       /* 1, 2, ..; 0 none yet */
    int kind;                           /* AN_* */
    char call[APRS_CALL];               /* who sent it (a frequency's object or QSY: the sender) */
    uint32_t khz;                       /* AN_FREQ: the frequency offered */
    int mode;                           /* AN_FREQ: RADIO_* to listen in */
    int32_t offset_khz;                 /* AN_FREQ, offset_known: the repeater's shift */
    int offset_known;
    int tone_kind, tone;                /* AN_FREQ: 0 none, 1 CTCSS (0.1 Hz), 2 DCS, 3 1750, 4 off */
    int qsy;                            /* AN_FREQ: from a QSY message */
    uint32_t dist_m;                    /* AN_NEAR */
    char text[APRS_NOTE_TEXT];          /* AN_MSG: the message; AN_FREQ: the object's name */
};

/* the aprs task: the memory taken (refused: no notices, the page goes on)
 * and given back */
void aprs_note_begin(void);
void aprs_note_end(void);
/* the aprs task, inside the library's frame callback: the frame copied
 * (one waits; a second before the poll is dropped) */
void aprs_note_frame(const char *tnc2, int len);
/* the aprs task, between its library calls: the frame read, the
 * positions heard (aprs_rx_pos) looked at; @now_s a clock in seconds */
void aprs_note_poll(uint32_t now_s);
/* any task: the newest notice into @out; its seq, 0 none */
uint32_t aprs_note_latest(struct aprs_notice *out);

/* ---- the parts, for the tests */
/* "SRC>DST,PATH:info": the source and destination calls and the info's
 * offset; 0, or -1 not a frame */
int aprs_note_split(const char *t, int len, char src[APRS_CALL], char dst[APRS_CALL], int *info);
/* a message ":ADDRESSEE:text{id": the addressee (spaces cut) and the text
 * (without the {id): the text's length, or -1 not a message or an ack/rej */
int aprs_note_msg(const char *info, int n, char to[APRS_CALL], char *text, int cap);
int aprs_note_same_call(const char *a, const char *b);     /* case aside */
int aprs_note_mode(uint32_t khz, int dstar);    /* RADIO_* to listen on @khz */
/* an AN_FREQ's numbers: "146.940 MHz -0.600 T100.0" (shift and tone when given) */
void aprs_note_freq_text(char *t, int size, const struct aprs_notice *n);
/* metres between two positions (degrees x 10^6), flat-earth: for "within
 * a few km"; past 1000 km anything large */
uint32_t aprs_note_dist_m(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2);

#endif
