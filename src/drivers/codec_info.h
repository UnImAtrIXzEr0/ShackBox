/* The audio codecs' kinds as our SHARC program found them (its DB000025
 * answer, src/dsp/codec_pick.h), put in words for the log. radio.c asks
 * for it once after each SHARC start and logs a line per codec, for
 * example
 *
 *       codec USB (IC301): AK4951 at 0x12 (pin and I2C probe agree)
 *
 * The decoding alone, the same on the radio and in the tests
 * (src/tests/test_codec_detect.c). */
#ifndef CODEC_INFO_H
#define CODEC_INFO_H

#include <stdint.h>

/* @w a word from the DSP: 1 if it is a DB000025 answer (0x0001xxxx) */
int codec_info_is_answer(uint32_t w);

/* Codec @which (0 the USB codec, 1 the speaker codec) of the DB000025
 * answer @w, as a line of text in @out (@max bytes, NUL-ended, cut if
 * longer). Returns 1 if the line is worth a warning (the pin and the
 * probe disagree, or the probe was not clear), else 0. */
int codec_info_text(uint32_t w, int which, char *out, int max);

#endif
