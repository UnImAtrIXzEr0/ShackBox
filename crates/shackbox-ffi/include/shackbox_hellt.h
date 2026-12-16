/* Full-resolution Feld Hell receive for Shackbox (shackbox-modes,
 * crates/hell/src/tall.rs and crates/shackbox-ffi/src/hellt_if.rs).
 *
 * Real Hell software sends 14 slots to a column at 245 slots a second (two
 * slots to a pixel of the plain 122.5 baud picture; Hell's "two pixel rule"
 * uses the halves). This gives columns of 14 grey slots, top first (0 off ..
 * 255 on), for a scrolling picture; there is no text. Where a column starts
 * is not in the signal: call sbx_hellt_rx_slip() until the picture reads
 * (14 slips come back round). The first couple of columns after the tone
 * appears may be wrong.
 *
 * Receive only, needs SSB audio (the audio tap is not in the Shackbox firmware yet). Tested
 * on a synthesiser; a real recording showed shapes but was not read as text.
 * Integers and pointers only. */
#ifndef SHACKBOX_HELLT_H
#define SHACKBOX_HELLT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int  sbx_hellt_rx_init(int rate_hz, int tone_hz);   /* 8000/12000/24000/48000; 0, or -1 */
void sbx_hellt_rx_slip(void);
void sbx_hellt_rx_push(const int16_t *x, int n);
int  sbx_hellt_rx_read(uint8_t *out, int max_cols); /* 14 bytes a column; returns columns */
int  sbx_hellt_rx_signal(void);
int  sbx_hellt_rx_lost(void);                       /* columns dropped, ring of 20 full */

#ifdef __cplusplus
}
#endif
#endif
