/* What the world map plots, gathered whether its page is open or not
 * (world_feed.c, the GUI task, once a second from main.c): the stations
 * placed by what the radio decodes, into world_st.h's list.
 *
 *   FT8 / FT4  a decode ending in a locator ("CQ N0CALL FN31", "... R FN31"):
 *              the sender at its locator's middle (ft8_rx.h)
 *   WSPR       each spot's call at its locator (wspr_rx.h)
 *   APRS       each station heard with a position (aprs_rx_pos)
 *   DV         each digital voice call that ended (the RX HISTORY,
 *              call_log.h: on the air or through the hotspot): D-STAR,
 *              YSF and M17 by the call sent, DMR and P25 by the source
 *              ID's call in IDS.BIN (ids.h); placed by the call's prefix
 *              (prefix.h), approximate: no position comes with them
 *
 * Each only while its receiver runs (FT8, WSPR and APRS decode while their
 * pages, or the BBS, have them on). Nothing here transmits or reaches the
 * network. */
#ifndef WORLD_FEED_H
#define WORLD_FEED_H

#include <stdint.h>
#include "world_st.h"

#define WORLD_DV_RECENT 3

struct world_dv {
    char call[WST_CALL];                /* "N0CALL", or "ID 1234567" not looked up */
    uint8_t mode;                       /* call_rx.h's CALL_DSTAR .. */
    uint8_t placed;                     /* on the map (approximately) */
    uint32_t at_s;                      /* world_feed_now() when it ended */
};

void world_feed_poll(void);             /* the GUI task, once a second */
const struct wst_list *world_feed_list(void);
uint32_t world_feed_now(void);          /* the list's clock: uptime seconds */
/* the newest digital voice calls, @i 0 the newest: 0, or -1 */
int world_feed_dv(int i, struct world_dv *out);
/* "D-STAR", "DMR", ... */
const char *world_feed_mode_name(int mode);

#endif
