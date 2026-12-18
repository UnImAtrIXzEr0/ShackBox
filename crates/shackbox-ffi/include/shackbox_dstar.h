/* D-STAR DR mode logic (shackbox-modes crates/dstar-dr,
 * crates/shackbox-ffi/src/dstar_if.rs): the UR / RPT1 / RPT2 routes for
 * local CQ, gateway CQ to another repeater ("/" + call + module), callsign
 * routing, reflector link/unlink/echo/info commands (a gateway-software
 * convention, not the JARL spec), the 41-byte radio header with its
 * P_FCS (CRC-16 X.25), a reply route from a received header, and the 8
 * nearest repeaters from a list file read line by line.
 *
 * Repeater fields are the call padded to 7 plus the module letter
 * ("N0RPT  B"); the gateway is module G. List formats: our own CSV
 * (Name,Call,Module,Frequency,Offset,Latitude,Longitude; MHz, signed
 * offset, decimal degrees) or the Icom style by column names (Repeater
 * Call Sign, Gateway Call Sign, Frequency, Dup, Offset, Latitude,
 * Longitude, Name: names from memory, not checked against a real file).
 *
 * Nothing here transmits; keying stays behind the firmware's transmit
 * switch, power cap, SWR trip and watchdog. PC-tested only. One task;
 * integers and pointers only. */
#ifndef SHACKBOX_DSTAR_H
#define SHACKBOX_DSTAR_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SBX_DSTAR_SIMPLEX  0
#define SBX_DSTAR_LOCAL    1
#define SBX_DSTAR_GATEWAY  2   /* arg: far repeater call, arg_module: its module */
#define SBX_DSTAR_CALLSIGN 3   /* arg: the station */
#define SBX_DSTAR_LINK     4   /* arg: reflector ("REF001"), arg_module */
#define SBX_DSTAR_COMMAND  5   /* arg_module: 'U' unlink, 'E' echo, 'I' info */

/* Fields of 8 characters plus NUL (9 bytes). 1 if built. */
int sbx_dstar_route(int kind, const char *rpt, int module, const char *arg, int arg_module,
                    char ur[9], char rpt1[9], char rpt2[9]);
/* The radio header; suffix up to 4 characters. 1 if made. */
int sbx_dstar_header(const char *my, const char *suffix, const char *ur, const char *rpt1,
                     const char *rpt2, uint8_t out[41]);
/* A received header: 1 if its P_FCS is right (outputs may be NULL). */
int sbx_dstar_parse(const uint8_t h[41], char ur[9], char rpt1[9], char rpt2[9], char my[9], char sfx[5]);
/* Route to answer the header's station (same repeater module, or simplex). */
int sbx_dstar_reply(const uint8_t h[41], char ur[9], char rpt1[9], char rpt2[9]);

struct sbx_dstar_rpt {
    uint32_t freq_hz;      /* output (receive) frequency */
    int32_t  offset_hz;    /* input minus output */
    int32_t  lat_e7;
    int32_t  lon_e7;
    uint32_t dist_m;
    char     name[17];
    char     rpt1[9];      /* "N0RPT  B" */
    char     gateway[9];   /* "N0RPT  G" */
    uint8_t  pad;
};                         /* 56 bytes */

/* Read a list, keeping the 8 nearest to (lat, lon) within max_m (0: any). */
void sbx_dstar_list_begin(int32_t lat_e7, int32_t lon_e7, uint32_t max_m);
int  sbx_dstar_list_line(const char *line, int len);   /* 1 if a repeater */
void sbx_dstar_list_stats(uint32_t *lines, uint32_t *bad);
int  sbx_dstar_near_count(void);
int  sbx_dstar_near_get(int i, struct sbx_dstar_rpt *out);   /* 0 nearest */

#ifdef __cplusplus
}
#endif
#endif
