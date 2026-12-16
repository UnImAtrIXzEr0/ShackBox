/* SSTV, Martin M1 (code 1) and M2 (code 2): 320 x 256 colour pictures.
 *
 * Receive: 12 kHz audio in (sbx_audio_add(12000, ...) feeds it), a
 * callback per line out. Transmit: audio samples out (an audio mode, so it
 * needs the audio transmit path the Shackbox firmware does not have yet), the picture
 * pulled line by line. Pixels are R, G, B bytes, 320 to a line (960 bytes).
 * Integers and pointers only. One task; callbacks must not call back in.
 *
 * The format is from memory of the published Martin descriptions and has not
 * been checked against another SSTV program. The receiver needs about 50 ms
 * of audio after the last line to finish it.
 */
#ifndef SHACKBOX_SSTV_H
#define SHACKBOX_SSTV_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* start(mode): a picture begins. line(y, rgb): line y (0..255) is in, rgb is
 * valid during the call only. end(lost): 0 = all 256 lines, 1 = sync lost. */
void sbx_sstv_rx_set(void (*start)(int mode),
                      void (*line)(int y, const uint8_t *rgb),
                      void (*end)(int lost));
void sbx_sstv_rx_reset(void);
int  sbx_sstv_rx_busy(void);
void sbx_sstv_rx_push(const int16_t *x, uint32_t n);

/* picture(y, rgb) must fill rgb[0..960) with line y. Returns 1 if started. */
int      sbx_sstv_tx_start(int mode, uint32_t rate, void (*picture)(int y, uint8_t *rgb));
/* Up to n samples; 0 when finished. */
uint32_t sbx_sstv_tx_read(int16_t *out, uint32_t n);

/* Seconds a whole picture takes; 0 for an unknown mode. */
uint32_t sbx_sstv_seconds(int mode);

#ifdef __cplusplus
}
#endif

#endif
