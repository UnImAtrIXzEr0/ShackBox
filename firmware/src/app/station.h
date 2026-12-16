/* Our station: the callsign and the grid square (station.c), kept in the
 * settings (ft8_call, ft8_grid) and used by FT8 transmit. Set from the
 * console ("ft8 call", "ft8 grid") or SET > My Station; both go through
 * these, so the same text is taken or refused either way.
 *
 * A call: 3 to STATION_CALL_MAX letters, digits and '/', at least one of
 * each of a letter and a digit, not starting or ending with '/', no two
 * '/' together ("W1AW", "N0CALL/P", "VE3/N0CALL"); case ignored, kept in
 * capitals.
 *
 * A grid: a Maidenhead square, two letters A..R and two digits ("FN31");
 * a six-character locator ("FN31pr") is taken and kept as its square.
 * Case ignored; kept as "FN31". */
#ifndef STATION_H
#define STATION_H

#define STATION_CALL_MAX 11             /* FT8_CALL_MAX; settings.ft8_call holds 11 + 0 */
#define STATION_GRID_LEN 4

/* @in as a call into @out (@size bytes, at least STATION_CALL_MAX + 1):
 * 0, or -1 (and @out "") if it is not one */
int station_call(const char *in, char *out, int size);
/* @in as a grid square into @out (STATION_GRID_LEN + 1 bytes): 0, or -1
 * (and @out "") if it is not one */
int station_grid(const char *in, char *out);

#endif
