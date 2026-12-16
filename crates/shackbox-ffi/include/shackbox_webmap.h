/* Station list for the Wi-Fi page (shackbox-modes, crates/aprs/src/json.rs and
 * crates/shackbox-ffi/src/webmap_if.rs).
 *
 * The radio's web server (Open705 src/wifi/web.c) calls this to answer a
 * request for the station list, e.g. GET /aprs/stations.json, and serves
 * web/aprsmap.html (this repository) for the page and the map file from the
 * card for the offline map (GET /aprs/map.o7m, raw bytes). The endpoint
 * names and the web.c changes are for the Open705 issue to agree; nothing in
 * Open705 is changed here.
 *
 * Output (integers only, six decimals for positions):
 *   {"now":5100,"own":{"lat":42.123456,"lon":-71.123456},"stations":[
 *     {"call":"W1AW","lat":41.714775,"lon":-72.727260,"sym":"/>","age":12,
 *      "spd":35,"crs":90,"cmt":"Mobile","obj":false}, ...]}
 * spd is tenths of a knot, crs degrees true, cmt the packet's comment (printable
 * ASCII, up to 40 bytes); all three are left out when unknown. The newest
 * stations come first. */
#ifndef SHACKBOX_WEBMAP_H
#define SHACKBOX_WEBMAP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* now: the clock the APRS table uses (seconds). has_own: 0 leaves "own" out.
 * Returns the length written (not NUL-terminated; always complete, valid
 * JSON: stations that do not fit are left out), 0 if even the empty list
 * does not fit, -1 for a null buffer. */
int sbx_webmap_stations_json(uint32_t now, int has_own, int32_t own_lat_e6, int32_t own_lon_e6, char *out, uint32_t cap);

#ifdef __cplusplus
}
#endif
#endif
