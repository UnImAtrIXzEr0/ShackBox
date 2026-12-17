/* Satellite tracking for ShackBox, receive side (shackbox-modes,
 * crates/sat and crates/shackbox-ffi/src/sat_if.rs).
 *
 * Load the satellites from the text of a card file (CelesTrak's "3LE" form:
 * an optional name line, then the two element lines; '#' lines and blank
 * lines skipped), give the station's GPS position, and ask where a
 * satellite is, what frequency to listen on for its downlink (Doppler),
 * its passes, and points for a sky plot. Orbits come from SGP4 (WGS-72,
 * checked against the published verification output of Vallado et al.
 * 2006). Near-earth orbits only (period under 225 minutes: the ISS and the
 * LEO amateur satellites); deep-space sets load but are marked unusable
 * (status SBX_SAT_E_DEEP_SPACE).
 *
 * Nothing here keys or tunes the radio. Integers and pointers only: times
 * are Unix milliseconds (UTC), angles centidegrees, positions microdegrees.
 * One task only. RAM: the table of SBX_SAT_MAX satellites is static. */
#ifndef SHACKBOX_SAT_H
#define SHACKBOX_SAT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SBX_SAT_MAX              64
#define SBX_SAT_NAME_LEN         24

/* Errors (negative returns; also sbx_sat_info's status, as a positive). */
#define SBX_SAT_E_INDEX          (-1)   /* no such satellite */
#define SBX_SAT_E_NO_OBSERVER    (-2)   /* sbx_sat_set_observer not called */
#define SBX_SAT_E_ARG            (-3)
#define SBX_SAT_E_TEXT           (-4)   /* file not UTF-8 */
#define SBX_SAT_E_ECCENTRICITY   (-11)  /* SGP4 error 1 */
#define SBX_SAT_E_MEAN_MOTION    (-12)  /* SGP4 error 2 */
#define SBX_SAT_E_PERTURBED_ECC  (-13)  /* SGP4 error 3 */
#define SBX_SAT_E_SEMI_LATUS     (-14)  /* SGP4 error 4 */
#define SBX_SAT_E_DECAYED        (-16)  /* SGP4 error 6: re-entered */
#define SBX_SAT_E_DEEP_SPACE     (-20)  /* period 225 min or more: not supported */

/* Load error codes (struct sbx_sat_load_error.code). */
#define SBX_SAT_TLE_TOO_SHORT    1
#define SBX_SAT_TLE_LINE_NUMBER  2
#define SBX_SAT_TLE_CHECKSUM     3
#define SBX_SAT_TLE_CATALOG      4      /* lines 1 and 2 differ */
#define SBX_SAT_TLE_BAD_FIELD    5
#define SBX_SAT_TLE_OUT_OF_RANGE 6
#define SBX_SAT_TLE_NOT_ASCII    7

struct sbx_sat_load_error {
    uint32_t line;          /* 1-based line where the broken set starts */
    uint8_t  code;          /* SBX_SAT_TLE_* */
    uint8_t  pad[3];
};

struct sbx_sat_info {
    uint32_t catalog;       /* NORAD number (Alpha-5 decoded) */
    uint32_t pad0;
    int64_t  epoch_ms;      /* element set epoch */
    uint32_t period_ds;     /* orbit period, tenths of a second; 0 if unusable */
    uint16_t incl_cdeg;
    uint8_t  status;        /* 0 usable, else -SBX_SAT_E_* */
    uint8_t  pad;
    char     name[SBX_SAT_NAME_LEN + 1];   /* NUL-terminated, may be empty */
    uint8_t  pad2[7];
};

struct sbx_sat_look {
    uint16_t az_cdeg;       /* 0..35999 from true north */
    int16_t  el_cdeg;       /* -9000..9000 */
    uint32_t range_m;
    int32_t  range_rate_mm_s;   /* negative while approaching */
    int32_t  sub_lat_e6;    /* point under the satellite */
    int32_t  sub_lon_e6;    /* -180..180 degrees */
    uint32_t alt_m;
};

struct sbx_sat_pass {
    int64_t  aos_ms;        /* rises through the minimum elevation */
    int64_t  tca_ms;        /* highest */
    int64_t  los_ms;        /* sets */
    int16_t  max_el_cdeg;
    uint16_t aos_az_cdeg;
    uint16_t tca_az_cdeg;
    uint16_t los_az_cdeg;
    uint8_t  flags;         /* 1: up at the window start, 2: up at its end */
    uint8_t  pad[7];
};

struct sbx_sat_point {
    int64_t  t_ms;
    uint16_t az_cdeg;
    int16_t  el_cdeg;
    uint32_t pad;
};

/* Replace the table with the satellites in `text` (len bytes). Returns how
 * many were kept (at most SBX_SAT_MAX), or SBX_SAT_E_ARG / SBX_SAT_E_TEXT.
 * Broken sets are skipped (see the two calls below). */
int  sbx_sat_load(const char *text, uint32_t len);
void sbx_sat_load_stats(uint32_t *broken, uint32_t *no_room);   /* either may be NULL */
int  sbx_sat_load_error(uint32_t i, struct sbx_sat_load_error *out);   /* first 8 kept */

int  sbx_sat_count(void);
int  sbx_sat_find(uint32_t catalog);                 /* index, or SBX_SAT_E_INDEX */
int  sbx_sat_info(uint32_t idx, struct sbx_sat_info *out);

/* The station (GPS): microdegrees and metres above the WGS-84 ellipsoid. */
int  sbx_sat_set_observer(int32_t lat_e6, int32_t lon_e6, int32_t height_m);

/* Where it is now. 0 or a negative error. */
int  sbx_sat_look(uint32_t idx, int64_t unix_ms, struct sbx_sat_look *out);

/* Listen here for a downlink of downlink_hz (Doppler corrected, 1 Hz). */
int  sbx_sat_rx_freq(uint32_t idx, int64_t unix_ms, uint32_t downlink_hz, uint32_t *rx_hz);

/* Passes above min_el_cdeg in [start, start + window_s] (window up to 14
 * days), at most cap (and 32), in time order. Returns how many. If the
 * orbit fails part way (a decay) the earlier passes are still returned and
 * *stopped gets the error, else 0 (stopped may be NULL). ~2900 orbit
 * evaluations a day of window, plus about 60 for each pass found. */
int  sbx_sat_passes(uint32_t idx, int64_t start_ms, uint32_t window_s, int16_t min_el_cdeg,
                     struct sbx_sat_pass *out, uint32_t cap, int *stopped);

/* Sky-plot points every step_s seconds from from_ms to to_ms (the last at
 * to_ms), at most cap. Returns how many, or an error. */
int  sbx_sat_track(uint32_t idx, int64_t from_ms, int64_t to_ms, uint32_t step_s,
                    struct sbx_sat_point *out, uint32_t cap);

/* Polar sky plot: zenith in the middle, horizon at radius_px, north up,
 * east right; x right and y down from the centre (below the horizon: rim). */
void sbx_sat_sky_xy(uint16_t az_cdeg, int16_t el_cdeg, uint16_t radius_px, int16_t *x, int16_t *y);

#ifdef __cplusplus
}
#endif

#endif
