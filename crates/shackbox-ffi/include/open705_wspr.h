/* WSPR transmit for Open705, in Rust (shackbox-modes, crates/wspr and
 * crates/shackbox-ffi/src/wspr_if.rs). Transmit only: receive is not
 * implemented. Call from the task that runs the modes, never from an
 * interrupt. No float or double by value (soft-float caller, hard-float
 * library). */
#ifndef OPEN705_WSPR_H
#define OPEN705_WSPR_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- struct dv_mode (transmit side; rx_* do nothing) ---- */
void o705_wspr_rx_start(void);
void o705_wspr_rx_samples(const int16_t *x, int n);
void o705_wspr_tx_start(void);
/* 1 while sending, 0 once all 162 symbols are out */
int  o705_wspr_tx_sample(int16_t mic, int16_t out[3]);
void o705_wspr_tx_stop(void);

/* ---- message and timing ---- */
int  o705_wspr_set_message(const char *call, const char *grid, int dbm); /* 0 or -1 */
int  o705_wspr_symbol(int i);               /* channel symbol 0..3 of 162, -1 if none */
void o705_wspr_set_offset_hz(int hz);       /* tones above the dial frequency, +-3000 */
/* seconds from UTC unix time to the next start (1 s into an even minute) */
uint32_t o705_wspr_seconds_to_start(uint32_t unix_seconds);
int  o705_wspr_symbols_sent(void);          /* 0..162 */
int  o705_wspr_tx_pending(void);

#ifdef __cplusplus
}
#endif
#endif
