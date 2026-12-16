/* Hellschreiber picture receive for Open705 (open705-modes,
 * crates/hell/src/picture.rs and crates/open705-ffi/src/hellt_if.rs):
 * Feld Hell, and FSK Hell (IZ8BLY's: ink on one tone, blank on another).
 *
 * Read as Hell has always been read: the tone's level cut into columns of 14
 * slots at 245 slots a second (17.5 columns a second; a slot is a half pixel
 * of the 14 x 7 Feld field, so real senders' half pixels are kept) by a
 * clock of the receiver's own. This gives columns of 14 grey slots, top
 * first (0 no ink .. 255 ink), for a scrolling picture; there is no text.
 * Nothing comes out while no signal is heard.
 *
 * Where a column starts is not in the signal: o705_hellt_rx_slip() moves it a
 * slot (14 come back round). The sender's clock against ours slants the
 * text: o705_hellt_rx_trim(). Or o705_hellt_rx_auto(1): real Hell fonts leave
 * blank slots at the top and bottom of a column, and auto keeps that band at
 * the column's edge (letters upright) and finds the sender's clock (no
 * slant) after a few seconds of text. Text with no such band (a font as tall
 * as the column) gives auto nothing to follow: it changes nothing then.
 * Auto and the trim are kept across o705_hellt_rx_init / _fsk.
 *
 * Receive only. Tested on synthetic audio and one real Feld Hell recording
 * (read as text); FSK Hell on synthetic audio only. Integers and pointers
 * only. */
#ifndef OPEN705_HELLT_H
#define OPEN705_HELLT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int  o705_hellt_rx_init(int rate_hz, int tone_hz);   /* Feld Hell; rate 8000/12000/24000/48000,
                                                     * tone 300..3000; 0, or -1 */
int  o705_hellt_rx_fsk(int rate_hz, int ink_hz, int blank_hz); /* FSK Hell: both tones 300..3000,
                                                     * 20..1000 Hz apart (IZ8BLY: ink 980,
                                                     * blank 1225); 0, or -1 */
void o705_hellt_rx_slip(void);
void o705_hellt_rx_push(const int16_t *x, int n);
int  o705_hellt_rx_read(uint8_t *out, int max_cols); /* 14 bytes a column; returns columns */
int  o705_hellt_rx_signal(void);
int  o705_hellt_rx_lost(void);                       /* columns dropped, ring of 20 full */
void o705_hellt_rx_auto(int on);                     /* column start and clock followed (default off) */
void o705_hellt_rx_trim(int ppm);                    /* the clock, -20000..20000 ppm (+: faster) */
int  o705_hellt_rx_clock(void);                      /* the trim in use, ppm (auto's when on) */
int  o705_hellt_rx_locked(void);                     /* 1: auto is following the text */

#ifdef __cplusplus
}
#endif
#endif
