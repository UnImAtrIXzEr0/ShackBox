/* WSPR receive for ShackBox (shackbox-modes, crates/wspr/src/rx.rs and
 * crates/shackbox-ffi/src/wsprrx_if.rs). Feed 12 kHz signed 16-bit mono
 * audio from the start of every even UTC minute; at the end of the
 * two-minute slot call finish and read the spots. The receiver (911 kB) is
 * in the receivers' shared work area: sbx_rxmode_claim(SBX_RXMODE_WSPR)
 * first (shackbox_rxmode.h); without it start and finish return -1. Decoding takes a second or two on the ARM: call finish from a
 * low-priority task. Not tested on a radio, and the audio tap it needs is
 * not in the ShackBox firmware yet. Integers and pointers only. */
#ifndef SHACKBOX_WSPRRX_H
#define SHACKBOX_WSPRRX_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SBX_WSPRRX_MAX_SPOTS 16

struct sbx_wsprrx_spot {
    char     call[7];       /* NUL-terminated */
    char     grid[5];       /* four characters, NUL-terminated */
    int8_t   dbm;
    uint8_t  pad;
    int32_t  freq_dhz;      /* audio Hz * 10 of the lowest tone; add the dial frequency
                               (the signal's centre is 22 higher) */
    int16_t  dt_ds;         /* start vs the nominal 1 s into the slot, tenths of a second */
    int16_t  snr_db;        /* in 2500 Hz */
};

int      sbx_wsprrx_start(void);                        /* at the start of an even minute: 0, -1 area not held */
void     sbx_wsprrx_push(const int16_t *samples, uint32_t n);
uint32_t sbx_wsprrx_seconds(void);
int      sbx_wsprrx_finish(void);                       /* number of spots; -1 area not held */
int      sbx_wsprrx_spot(int i, struct sbx_wsprrx_spot *out);   /* 0, or -1 */

/* MarsChat frames heard in the slot (shackbox_marschat.h): kept apart from
 * the spots by sbx_wsprrx_finish. A decode that passes MarsChat's check is
 * MarsChat even if it would unpack as WSPR (about 1 real WSPR message in
 * 350 does). */
struct sbx_wsprrx_frame {
    uint8_t  bits[7];       /* the 50 bits, the first sent the top of bits[0] */
    uint8_t  pad;
    int32_t  freq_dhz;
    int16_t  dt_ds;
    int16_t  snr_db;
};

int      sbx_wsprrx_mc_count(void);
int      sbx_wsprrx_mc_frame(int i, struct sbx_wsprrx_frame *out);  /* 0, or -1 */

#ifdef __cplusplus
}
#endif
#endif
