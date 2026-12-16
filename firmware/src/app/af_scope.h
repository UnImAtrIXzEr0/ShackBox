/* The AUDIO page's numbers (af_scope.c): levels in dBFS, the spectrum's
 * bins to columns and to dBFS, where the oscilloscope's trace starts. No
 * LVGL and no radio here, so the host tests run it (tests/test_af_scope.c).
 * Levels are tenths of a dB; 0 dBFS a sample of 32768 (a full-scale sine's
 * peak). */
#ifndef AF_SCOPE_H
#define AF_SCOPE_H

#include <stdint.h>

#define AF_SILENT (-999)                /* no level: all samples 0 */

/* audio_spec()'s tenths of a dB for a full-scale sine's bin (a 1 kHz tone
 * of amplitude 32767, measured in tests/test_af_scope.c): its dBFS is
 * db10 - AF_SPEC_FS */
#define AF_SPEC_FS 780

/* 100 log10(@p), @p >= 1 (tenths of a dB of a power); 0 for 0 */
int af_db10(uint64_t p);

/* @n samples' peak and RMS in tenths of dBFS (AF_SILENT for silence).
 * A full-scale sine: peak 0, RMS -30. */
void af_level(const int16_t *x, int n, int *peak10, int *rms10);

/* @bins of audio_spec()'s (bin 0 first) into @cols columns, each the
 * highest of the bins it covers (@bins >= @cols), in tenths of dBFS */
void af_columns(const int16_t *db10, int bins, int cols, int16_t *out);

/* the row (0 the top, @h - 1 the bottom) of @dbfs10 on a scale whose top
 * is @ref10 and which spans @range10 below it; clipped to the scale */
int af_row(int dbfs10, int ref10, int range10, int h);

/* Where the oscilloscope's trace starts in @x (@n samples, oldest first)
 * so that @need samples follow: the newest rising zero crossing that came
 * from below -@th within the 32 samples before it; n - need (free running)
 * without one. */
int af_trigger(const int16_t *x, int n, int need, int th);

#endif
