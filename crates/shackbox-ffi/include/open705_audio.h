/* Receive audio feed: one sample at a time in, blocks at each decoder's rate out.
 *
 * Open705's remote-audio feed calls one function pointer per sample
 * (scope_audio_sample); point it at o705_audio_feed (or call it from the
 * existing hook) and register the decoders here. Integers and pointers only.
 * One task; a consumer must not call back into this interface.
 *
 * Rates: the feed can be 8, 9.6, 12, 16, 24 or 48 kHz; a consumer can take any
 * rate for which out/gcd(in,out) <= 8 (12 kHz from any of those works).
 */
#ifndef OPEN705_AUDIO_H
#define OPEN705_AUDIO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Rate of the samples fed in. Drops every consumer: add them again. */
void o705_audio_set_rate(uint32_t hz);

/* Add a consumer: callback(samples, n) gets 64 samples at a time at out_hz.
 * Returns its number (0..3), or -1: no room, NULL callback, or no conversion.
 * The callback must match: void cb(const int16_t *x, int n). A decoder whose
 * push function returns int or takes uint32_t needs a small wrapper. */
int  o705_audio_add(uint32_t out_hz, void (*callback)(const int16_t *x, int n));
void o705_audio_remove(int id);

/* One sample of the feed. */
void o705_audio_feed(int16_t x);

#ifdef __cplusplus
}
#endif

#endif
