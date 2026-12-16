/* SSTV PD modes, receive only (sstv_pd.c): the PD family's pictures from
 * 12 kHz audio, scaled to SSTV's 320-wide picture (sstv_pic.h). Integers
 * only, no allocation, no FreeRTOS: the host tests run it
 * (tests/test_sstv_pd.c). Martin M1/M2 stay with open705-modes' decoder
 * (open705_sstv.h); sstv_rx.c feeds both and lets one picture in at a time.
 *
 * The format, every number below, is from JL Barber (N7CXI), "Proposal for
 * SSTV Mode Specifications", Dayton SSTV forum, 20 May 2000 (the PD modes:
 * Don Rotier and Paul Turner; docs/PROVENANCE.md):
 *
 *   the header: 1900 Hz 300 ms, 1200 Hz 10 ms, 1900 Hz 300 ms, the VIS:
 *   a 1200 Hz start bit, seven bits LSB first and an even parity bit
 *   (1100 Hz a one, 1300 Hz a zero), a 1200 Hz stop bit, each 30 ms; the
 *   picture begins right after the stop bit.
 *
 *   then for each pair of lines: sync 20.000 ms at 1200 Hz, porch
 *   2.080 ms at 1500 Hz, then four scans of the same length: Y of the
 *   first line, R-Y and B-Y (each the two lines' average), Y of the second
 *   line. 1500..2300 Hz is 0..255 (3.1372549 Hz a step); Y, R-Y, B-Y to
 *   RGB by the paper's Appendix B (ITU-R BT.601 scaling).
 *
 *   mode   VIS  size     a scan (ms)  the paper's time (s)
 *   PD50   93   320x256   91.520       49.7
 *   PD90   99   320x256  170.240       90.0
 *   PD120  95   640x496  121.600      126.1
 *   PD160  98   512x400  195.584      160.9
 *   PD180  96   640x496  183.040      187.1
 *   PD240  97   640x496  244.480      248.0
 *   PD290  94   800x616  228.800      288.7
 *
 * The picture comes out 320 pixels wide (each a mean over its part of the
 * scan) and lines * 320 / width rows tall (PD120: 320 x 248), each row the
 * mean of the source rows it covers; the rest of SSTV's 256 rows stay as
 * they were. Modes are named by their VIS code (93..99), apart from
 * open705-modes' 1 and 2 (Martin).
 *
 * Checked only against our own encoder written from the same paper
 * (tests/test_sstv_pd.c): never against another SSTV program, a recording
 * or a station on the air. */
#ifndef SSTV_PD_H
#define SSTV_PD_H

#include <stdint.h>

#define SSTV_PD_W     320               /* the picture's width out */
#define SSTV_PD_RING  4096              /* frequencies kept: more than a scan of PD240 (0.245 s) */
#define SSTV_PD_BLKS  512               /* 1 ms means kept for the VIS: 0.5 s */
#define SSTV_PD_TAPS  31

struct sstv_pd_mode {
    uint8_t vis;
    const char *name;
    uint16_t w, lines;                  /* the picture as sent */
    uint32_t scan_us;                   /* each of Y, R-Y, B-Y, Y */
};

/* the mode of VIS code @vis, or 0 */
const struct sstv_pd_mode *sstv_pd_mode(int vis);
/* the rows it fills in the 320-wide picture; 0 not a PD mode */
int sstv_pd_rows(int vis);
/* a whole picture, VIS header not counted, in tenths of a second; 0 not a PD mode */
int sstv_pd_tenths(int vis);

struct sstv_pd_cb {
    void (*start)(int vis);
    void (*line)(int y, const uint8_t *rgb);    /* y 0..rows-1; 320 R, G, B; valid in the call only */
    void (*end)(int lost);                      /* 0 all lines, 1 sync lost */
};

struct sstv_pd {
    struct sstv_pd_cb cb;
    /* the frequency estimate */
    int16_t xi[2 * SSTV_PD_TAPS], xq[2 * SSTV_PD_TAPS];  /* mixed down, each twice */
    int xn;                             /* where the next goes */
    int ph;                             /* the mixer's place, 0..119 */
    int32_t li, lq;                     /* the last filtered sample */
    int64_t n;                          /* samples in */
    int16_t f[SSTV_PD_RING];            /* the frequency, quarter Hz */
    /* the VIS */
    int32_t blk_sum;
    int32_t blk[SSTV_PD_BLKS];          /* 1 ms sums of f */
    uint32_t nb;                        /* blocks done */
    int cand;                           /* a header seen: its best place below */
    uint32_t cand_first, cand_at;
    int32_t cand_score, cand_off4;
    int cand_vis;
    /* the picture */
    const struct sstv_pd_mode *m;       /* receiving; 0 looking for a VIS */
    int64_t pred;                       /* the next sync's start, samples << 16 */
    int64_t period, nominal;            /* a pair of lines, samples << 16 */
    int32_t off4;                       /* the tuning: quarter Hz off */
    int frame, frames, miss, rows;
    int stage;                          /* 0 the sync next, 1..4 that scan, 5 the pair done */
    int64_t t, base, scan;              /* this pair's sync, its first scan, a scan: samples << 16 */
    int acc_n, acc_row;                 /* source rows in acc[], the row they make */
    uint8_t comp[4][SSTV_PD_W];         /* Y0, R-Y, B-Y, Y1 */
    uint16_t acc[SSTV_PD_W * 3];
    uint8_t rgb[SSTV_PD_W * 3];
};

void sstv_pd_init(struct sstv_pd *d, const struct sstv_pd_cb *cb);
void sstv_pd_reset(struct sstv_pd *d);  /* looking for a VIS again, nothing reported */
int sstv_pd_busy(const struct sstv_pd *d);
void sstv_pd_push(struct sstv_pd *d, const int16_t *x, uint32_t n);

#endif
