/* DSB (double sideband, suppressed carrier) and ISB (independent
 * sidebands) on complex baseband (shackbox-modes crates/sideband,
 * crates/shackbox-ffi/src/sideband_if.rs).
 *
 * Complex baseband: interleaved I, Q in Q15 with the (suppressed) carrier
 * at 0 Hz; the upper sideband is the positive frequencies. Rates 12000,
 * 24000 or 48000 (the filter is 255, 511 or 1023 taps, the same 21 ms; the
 * work per sample grows with the rate, so 12000 is the one to use on the
 * ARM; time on the Cortex-A9 not measured). Delay input to output: half
 * the filter (127, 255 or 511 samples).
 *
 * Memory: no static state. Ask the size, give that many bytes, 8-byte
 * aligned (heap while the page is open), and the init builds the object in
 * it; the buffer pointer is the handle. A bad handle (never built, wrong
 * kind, wrong mode) makes every call return -1 or 0.
 *
 * Receive: DSB gives one audio channel; a Costas loop (on by default) finds
 * the suppressed carrier's phase and up to +-50 Hz of frequency error. ISB
 * gives stereo: lower sideband left and upper right (swap with
 * sbx_isb_rx_set_swap). The opposite sideband is about 100 dB down in the
 * PC tests (no radio audio tried).
 *
 * TRANSMIT IS LIBRARY ONLY. The tx functions compute I/Q samples and key
 * nothing; the firmware has no SSB/IQ transmit path yet. Any use must sit
 * behind the transmit switch (OFF by default), the maximum transmit power
 * cap, the SWR trip and the transmit watchdog, and be checked on the bench
 * (dummy load, low power, spectrum) first. DSB and ISB occupy twice the
 * bandwidth of SSB (5.4 kHz at the default 300..2700 Hz band). */
#ifndef SHACKBOX_SIDEBAND_H
#define SHACKBOX_SIDEBAND_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

uint32_t sbx_sideband_rx_bytes(void);
uint32_t sbx_sideband_tx_bytes(void);

/* Build in mem (bytes long) at rate. 1 if done, 0 if not (then the
 * buffer is not a handle). */
int sbx_dsb_rx_init(void *mem, uint32_t bytes, int rate);
int sbx_isb_rx_init(void *mem, uint32_t bytes, int rate);
int sbx_dsb_tx_init(void *mem, uint32_t bytes, int rate);
int sbx_isb_tx_init(void *mem, uint32_t bytes, int rate);

/* Audio band of each sideband, Hz (default 300..2700): lo >= 100,
 * hi <= 6000 and <= 3/8 of the rate, hi - lo >= 500. 1 if taken. */
int sbx_sideband_rx_set_band(void *rx, int lo, int hi);
int sbx_sideband_tx_set_band(void *tx, int lo, int hi);

/* DSB receive: carrier tracking on/off (1 if taken); the frequency error
 * found in millihertz; a lock measure in percent, -100..100 (100 locked
 * with no noise; noise in the band lowers it, about 30 at 11 dB SNR). */
int sbx_dsb_rx_set_costas(void *rx, int on);
int sbx_dsb_rx_offset_mhz(void *rx);
int sbx_dsb_rx_lock_pct(void *rx);

/* ISB receive: 1 puts the upper sideband on the left. 1 if taken. */
int sbx_isb_rx_set_swap(void *rx, int swap);

/* n complex samples (2n int16) in. DSB: n audio samples out. ISB: n
 * stereo pairs (2n int16: left, right) out. Returns n or -1. */
int sbx_dsb_rx_process(void *rx, const int16_t *iq, int n, int16_t *out);
int sbx_isb_rx_process(void *rx, const int16_t *iq, int n, int16_t *stereo);

/* LIBRARY ONLY (see above). n audio samples in (ISB: upper and lower, each
 * sent at half level), n complex samples (2n int16) out. Returns n or -1. */
int sbx_dsb_tx_process(void *tx, const int16_t *audio, int n, int16_t *iq);
int sbx_isb_tx_process(void *tx, const int16_t *upper, const int16_t *lower, int n, int16_t *iq);

#ifdef __cplusplus
}
#endif
#endif
