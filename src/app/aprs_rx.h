/* APRS receive on the radio (aprs_rx.c), receive only: the receive audio
 * (the DSP's 16 kHz remote-audio feed, as FT8's: what the speaker gets
 * before its volume, squelched) taken to 24 kHz (aprs_view.h) and decoded
 * by open705-modes' AFSK 1200 modem, HDLC, AX.25 and APRS parser
 * (include/open705_aprs.h, linked from libopen705_modes.a) in a task of
 * its own, "aprs", one over the idle task. In FM the speaker's audio is
 * the discriminator de-emphasized: the modem's per-tone AGC takes the
 * twist, so the SHARC needs no APRS mode of its own.
 *
 * Every call into the library is this task's (the library keeps one state
 * and is built hard-float): the page reads a copy, struct aprs_snap, made
 * once a second and on each frame. Nothing here sends: no call, beacon,
 * digipeater or message is ever set up, and the library's transmitter
 * (dv_aprs) is not given to the modes' task. */
#ifndef APRS_RX_H
#define APRS_RX_H

#include <stdint.h>
#include "aprs_view.h"

#define APRS_ROWS  32                   /* the list: the stations heard last */
#define APRS_DOTS  48                   /* the radar's stations */
#define APRS_RINGS 6

struct aprs_row {
    char call[APRS_CALL];
    char sym[3];                        /* the symbol's table and code, "/>" */
    char dist[12];                      /* "2.5 km"; "" without a GPS fix */
    int16_t brg;                        /* degrees true; -1 without a fix */
    uint32_t age_s;
    char comment[41];
    char path[APRS_PATH];               /* the digipeaters of its last frame; "" direct */
};

struct aprs_dot {
    int16_t x, y;                       /* in the radar's window */
    uint8_t fade;                       /* 255 new .. 64 old */
    uint8_t draw;                       /* 0: a nearer station is in the way */
    char sym;                           /* the symbol's code */
    char call[APRS_CALL];
};

struct aprs_ring {
    uint16_t r;                         /* pixels */
    char label[12];
};

struct aprs_snap {
    uint32_t seq;                       /* counts the copies */
    uint32_t frames;                    /* good frames heard */
    uint32_t lost;                      /* times the audio overran */
    int stations;                       /* in the library's table (at most 256) */
    int fix;                            /* the GPS has a position: distances and the radar */
    int n_rows, n_dots, n_rings;
    uint32_t m_per_px;                  /* the radar's scale */
    struct aprs_row row[APRS_ROWS];     /* newest first */
    struct aprs_dot dot[APRS_DOTS];
    struct aprs_ring ring[APRS_RINGS];
};

void aprs_rx_init(void);                /* the task, once, from main */
void aprs_rx_sample(int16_t s);         /* the radio task: a sample of the feed */
void aprs_rx_on(int on);                /* decode (the feed on), or stop */
/* the radar's window, pixels, and scale, metres a pixel (aprs_scale_step) */
void aprs_rx_view(uint16_t w, uint16_t h, uint32_t m_per_px);
uint32_t aprs_rx_seq(void);             /* the copy's number: a new one to draw */
void aprs_rx_snap(struct aprs_snap *out);

#endif
