/* SET > Connectors' lines (conn.c), made from the live values apart from
 * LVGL so the host tests check them. */
#ifndef CONN_H
#define CONN_H

#include <stdint.h>

/* the AF output: where the DSP sends the receive audio (radio_audio_route:
 * 1 speaker, 2 headset, 3 both, else not told yet) and the setting it
 * comes from (radio_audio_out: 0 AUTO, 1 SPK, 2 HEADSET, 3 BOTH), as
 * "Speaker (AUTO)" */
void conn_af(char *out, int size, int route, int setting);

/* bytes received and sent, as "in 1234 B, out 5.6 kB" */
void conn_traffic(char *out, int size, uint32_t in, uint32_t out_bytes);

#endif
