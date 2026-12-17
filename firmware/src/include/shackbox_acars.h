/* ACARS receive for ShackBox (shackbox-modes, crates/acars and
 * crates/shackbox-ffi/src/acars_if.rs).
 *
 * Plain-old VHF ACARS: 2400 bit/s MSK (1200 and 2400 Hz tones) on an AM
 * carrier, on the airband (131.550 MHz worldwide, 131.725 Europe, 130.025,
 * 129.125, 130.450, 131.125 US and others). Push the radio's AM receive
 * audio at 12000 Hz (signed 16-bit mono) and take each decoded message.
 *
 * The block check (BCS, CRC-16 0x8408 reflected, start 0) is checked:
 * bcs_ok = 0 marks a message that failed it; show it as failed, never as
 * good. Positions (labels H1 and 20, "POS" + N/S 5 digits + E/W 6 digits)
 * are read as thousandths of a degree: UNCONFIRMED; show the raw text
 * (text[pos_at .. pos_at + 13]) with it.
 *
 * Receive only: nothing here transmits. Listening is allowed in the US;
 * in the UK (WTA 2006 s.48) and Germany it is an offence, and Japan
 * forbids divulging or using what is heard. Decoded on one real recording
 * and synthetic audio; not yet on the radio. Integers and pointers only;
 * one task. */
#ifndef SHACKBOX_ACARS_H
#define SHACKBOX_ACARS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct sbx_acars_msg {
    char addr[8];           /* address field as sent (7 chars), NUL-terminated */
    char reg[8];            /* registration: the address without leading '.' padding */
    char flight[8];         /* downlinks: the 6-char flight id; "" otherwise */
    char msg_no[8];         /* downlinks: the 4-char message number; "" otherwise */
    uint8_t mode;           /* '2': category A */
    uint8_t ack;            /* technical ack; 0x15 = NAK */
    uint8_t label[2];       /* e.g. 'H','1' */
    uint8_t block_id;       /* first block's id: '0'..'9' downlink, letters uplink */
    uint8_t bcs_ok;         /* 1: every block passed the BCS; 0: FAILED */
    uint8_t complete;       /* 1: ended with ETX; 0: blocks missing at the end */
    uint8_t blocks;         /* blocks joined (multi-block messages) */
    uint8_t has_pos;        /* 1: lat/lon below are set */
    uint8_t reserved;
    uint16_t text_len;      /* text bytes (without the NUL) */
    uint16_t parity_errors; /* characters with wrong parity */
    uint16_t pos_at;        /* where the raw position starts in the text */
    int32_t lat_mdeg;       /* thousandths of a degree, north + (UNCONFIRMED) */
    int32_t lon_mdeg;       /* thousandths of a degree, east + (UNCONFIRMED) */
    uint32_t seq;           /* counts messages since sbx_acars_init */
};

struct sbx_acars_counts {
    uint32_t syncs;         /* sync sequences found */
    uint32_t bad_headers;   /* syncs with no block after them */
    uint32_t too_long;      /* no ETX/ETB within 220 text characters */
    uint32_t good;          /* blocks that passed the BCS */
    uint32_t failed;        /* blocks that failed it */
    uint32_t repeats;       /* resends of a good block (given once) */
    uint32_t msgs_lost;     /* messages dropped: the queue (4) was full */
};

#define SBX_ACARS_IN_BLOCK  1   /* sbx_acars_state() bits */
#define SBX_ACARS_BUILDING  2   /* a multi-block message waits for its next block */
#define SBX_ACARS_TEXT_MAX  880 /* text kept per message (4 blocks) */

int  sbx_acars_init(int rate_hz);          /* 12000 only: 0, or -1; forgets everything */
void sbx_acars_push(const int16_t *x, int n);
int  sbx_acars_state(void);                /* SBX_ACARS_* bits */
void sbx_acars_flush(void);                /* give a multi-block message now (incomplete) */
void sbx_acars_counts(struct sbx_acars_counts *out);
/* 1 and the oldest waiting message (text NUL-terminated, cut to cap - 1),
 * or 0: none */
int  sbx_acars_take(struct sbx_acars_msg *m, char *text, int cap);

#ifdef __cplusplus
}
#endif
#endif
