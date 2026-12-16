/* APRS radar view for Shackbox (shackbox-modes, crates/aprs/src/radar.rs and
 * crates/shackbox-ffi/src/radar_if.rs). Your position is the centre of the
 * screen, north is up, each heard station sits at its bearing and distance
 * (great-circle, so it holds at any range, across the date line and near
 * the poles). This says where things go, how bright to draw them and which
 * to leave out when they pile up; the drawing is the Shackbox firmware's LVGL side.
 * Positions are microdegrees, scale is metres per pixel, times are seconds
 * on the clock the APRS station table uses. Integers and pointers only. */
#ifndef SHACKBOX_RADAR_H
#define SHACKBOX_RADAR_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct sbx_radar_item {
    uint16_t station;       /* index for sbx_aprs_station_get */
    int16_t  x, y;          /* pixels from the top-left corner */
    uint16_t bearing_deg;   /* 0..359, true */
    uint32_t dist_m;
    uint32_t age_s;
    uint16_t course_deg;    /* 0 if unknown */
    uint16_t speed_dkn;     /* tenths of a knot, 0 if unknown */
    uint8_t  fade;          /* brightness 255 down to 64 */
    uint8_t  symbol_table;  /* APRS symbol table character */
    uint8_t  symbol_code;
    uint8_t  moving;
    uint8_t  draw;          /* 0: a more important station is within min_dist */
    uint8_t  pad[3];
};

struct sbx_radar_ring {
    uint32_t metres;
    uint16_t radius_px;
    uint16_t pad;
};

/* Set the view: own position, scale (1..1,000,000), window size, the age at
 * which stations start to fade and the age at which they are dropped. 0, or
 * -1 for a value out of range (the old view is kept). */
int  sbx_radar_set(int32_t own_lat_e6, int32_t own_lon_e6, uint32_t m_per_px,
                    uint16_t width, uint16_t height, uint32_t fade_after_s, uint32_t expire_s);
int  sbx_radar_set_own(int32_t own_lat_e6, int32_t own_lon_e6);   /* a new GPS fix */
void sbx_radar_zoom_in(void);                                    /* halves metres per pixel */
void sbx_radar_zoom_out(void);
uint32_t sbx_radar_scale(void);                                  /* 0 if no view */

/* Heard stations inside the window and not expired. min_dist is the keep-out
 * in pixels (0 draws all). Returns how many were written (at most cap), or
 * -1 if no view is set. */
int  sbx_radar_items(uint32_t now, uint16_t min_dist, struct sbx_radar_item *out, uint32_t cap);

/* Range rings 1-2-5 apart, at least min_gap_px apart, inside the shorter side. */
int  sbx_radar_rings(uint16_t min_gap_px, struct sbx_radar_ring *out, uint32_t cap);

/* The drawn item nearest a touch, within radius_px: its index, or -1. */
int  sbx_radar_hit(const struct sbx_radar_item *items, uint32_t n, int16_t x, int16_t y, uint16_t radius_px);

/* "850 m", "2.5 km", "42 km" (not NUL-terminated); returns the length. */
int  sbx_radar_format_distance(uint32_t metres, char *out, uint32_t cap);

#ifdef __cplusplus
}
#endif
#endif
