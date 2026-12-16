/* SET > Others' Information (others.c): the lines it shows, made from the
 * live values, apart from LVGL so the host tests check them. */
#ifndef OTHERS_H
#define OTHERS_H

#include <stdint.h>
#include "gps.h"

/* A tag of 8 characters from its two version replies (drivers/dsp.c,
 * docs/ic705/DSP.md "Versions"): each an F word, the 4th character as a
 * digit, then the first three ("3060" is F0333036). Either reply missing
 * or not a tag: "-". @out holds 9. */
void others_tag(uint32_t first, uint32_t second, char *out);

/* @secs as "1:02:03", or "2 d 01:02:03" past a day */
void others_uptime(char *out, int size, uint32_t secs);

/* the GNSS receiver: off, not answering, looking, or its fix */
void others_gps(char *out, int size, const struct gps_state *g);

#endif
