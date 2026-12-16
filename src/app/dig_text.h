/* The text a receive-only digital mode has decoded (dig_text.c), for the
 * CW and RTTY pages: the newest DIG_TEXT_N characters, printable ASCII and
 * line breaks only, tidied as they come. No RTOS, for the host tests: the
 * caller keeps the writer and the reader apart. */
#ifndef DIG_TEXT_H
#define DIG_TEXT_H

#include <stdint.h>

#define DIG_TEXT_N 640

struct dig_text {
    char buf[DIG_TEXT_N + 1];           /* NUL-terminated */
    uint16_t len;
    uint32_t seq;                       /* changes with every change */
};

void dig_text_clear(struct dig_text *t);
/* One character in. Kept: ' ' to '~'; CR, LF (any run of them, as RTTY's
 * CR CR LF) give one line break; TAB a space. No space at a line's start
 * or after another. Full: the oldest quarter or so goes, up to a word. */
void dig_text_put(struct dig_text *t, int c);

#endif
