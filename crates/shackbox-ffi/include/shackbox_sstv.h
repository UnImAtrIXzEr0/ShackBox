/* SSTV. Mode codes: 1 Martin M1, 2 Martin M2, 3 Scottie S1, 4 Scottie S2,
 * 5 Scottie DX, 6 Robot 36, 7 Robot 72, 8 PD90, 9 PD120, 10 PD180.
 * Sizes: 320 x 256, except Robot (320 x 240) and PD120/PD180 (640 x 496):
 * ask sbx_sstv_width() / sbx_sstv_height(). Receive starts with only Martin
 * M1 and M2 enabled (as before these modes were added); sbx_sstv_rx_modes()
 * lets the others in.
 *
 * Receive: 12 kHz audio in (sbx_audio_add(12000, ...) feeds it), a
 * callback per line out. Transmit: audio samples out (an audio mode, so it
 * needs the audio transmit path the ShackBox firmware does not have yet), the picture
 * pulled line by line. Pixels are R, G, B bytes, width x 3 bytes a line.
 * Integers and pointers only. One task; callbacks must not call back in.
 *
 * Timings and VIS codes are from the Dayton Paper (J. L. Barber N7CXI); none of
 * it has been checked against another SSTV program or a real recording. The receiver needs about 50 ms
 * of audio after the last line to finish it.
 */
#ifndef SHACKBOX_SSTV_H
#define SHACKBOX_SSTV_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* start(mode): a picture begins. line(y, rgb): line y (0..height-1) is in,
 * width x 3 bytes, valid during the call only; lines come in order (Robot 36
 * and PD hand over two at a time). end(lost): 0 = all lines, 1 = sync lost. */
void sbx_sstv_rx_set(void (*start)(int mode),
                      void (*line)(int y, const uint8_t *rgb),
                      void (*end)(int lost));
void sbx_sstv_rx_reset(void);
int  sbx_sstv_rx_busy(void);
void sbx_sstv_rx_push(const int16_t *x, uint32_t n);
/* Modes that may start a received picture: bit (code - 1) for each. At start
 * 0x3 (M1, M2). Returns the mask now in force; 0x3ff is every mode. */
uint32_t sbx_sstv_rx_modes(uint32_t mask);

/* picture(y, rgb) must fill rgb[0 .. width x 3) with line y. Returns 1 if
 * started. */
int      sbx_sstv_tx_start(int mode, uint32_t rate, void (*picture)(int y, uint8_t *rgb));
/* Up to n samples; 0 when finished. */
uint32_t sbx_sstv_tx_read(int16_t *out, uint32_t n);

/* Seconds a whole picture takes; 0 for an unknown mode. */
uint32_t sbx_sstv_seconds(int mode);
/* Pixels a line and lines a picture; 0 for an unknown mode. */
uint32_t sbx_sstv_width(int mode);
uint32_t sbx_sstv_height(int mode);

#ifdef __cplusplus
}
#endif

#endif
