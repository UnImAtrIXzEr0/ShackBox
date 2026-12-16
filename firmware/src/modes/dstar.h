/* D-STAR on the ARM (dstar.c): receiver and transmitter, the mode
 * dv_dstar (modes.h). */
#ifndef DSTAR_H
#define DSTAR_H
#include <stdint.h>

struct dstar_stats {
    uint32_t syncs, lost, headers, headers_bad, syncs_missed, voice, calls;
    uint32_t tx_starts, tx_frames, underruns;
    int tx_peak;
};
extern struct dstar_stats dstar_stats;

/* What is received of each call, as it comes (app/pic.c keeps calls with
 * data): DSTAR_TAP_BEGIN the call began; DSTAR_TAP_HEADER its radio header
 * (@p: 1 if its P_FCS was right, then its 41 bytes; also when resent);
 * DSTAR_TAP_FRAME a frame (@p: its number 0..20, 0 the one with the data
 * sync, then its 96 bits as on the air, 12 bytes); DSTAR_TAP_END the call
 * ended. Called from the task that runs the mode; NULL: none. */
#define DSTAR_TAP_BEGIN  'B'
#define DSTAR_TAP_HEADER 'H'
#define DSTAR_TAP_FRAME  'F'
#define DSTAR_TAP_END    'E'
extern void (*dstar_tap)(int what, const uint8_t *p, int n);

#endif
