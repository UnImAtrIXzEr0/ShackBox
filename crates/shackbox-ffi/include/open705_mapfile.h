/* Baked street-map files for Open705 (shackbox-modes, crates/mapfile and
 * crates/shackbox-ffi/src/mapfile_if.rs; format: docs/MAP_FORMAT.md).
 *
 * A map file is made on a PC by tools/mapbake from OpenStreetMap data and
 * copied to the SD card. The firmware gives size and read callbacks over the
 * file (FAT), checks it once with o705_mapfile_open (header, length and a
 * CRC-32 over all of it), picks the file that covers the GPS position, and
 * draws it through the window set with o705_map_set_view: each visible line
 * piece arrives already clipped and in screen pixels. A bad or cut file is
 * a negative code, never a crash.
 *
 * The map data is (c) OpenStreetMap contributors (ODbL): the screen showing
 * it must say so. Integers and pointers only. One task; the callbacks must
 * not call back into this interface. About 1.3 kB of static memory. */
#ifndef OPEN705_MAPFILE_H
#define OPEN705_MAPFILE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct o705_mapsrc {
    uint32_t (*size)(void *ctx);                                           /* file size in bytes */
    uint32_t (*read)(void *ctx, uint32_t offset, uint8_t *buf, uint32_t n); /* bytes read */
    void *ctx;
};

struct o705_mapinfo {
    int32_t  min_lat_e6, min_lon_e6, max_lat_e6, max_lon_e6;   /* the area, microdegrees */
    uint32_t step_e6;                                          /* microdegrees per grid unit */
    uint32_t records;
    uint32_t payload_len;
};

/* Line kinds in the segment callback. */
enum { O705_MAP_ROAD_MINOR = 0, O705_MAP_ROAD_MAJOR = 1, O705_MAP_HIGHWAY = 2, O705_MAP_WATER = 3 };

/* 0 and *info filled; or -1 short or cut, -2 not a map file, -3 unknown
 * version, -4 bad header, -5 checksum, -6 bad record, -7 bad arguments. */
int o705_mapfile_open(const struct o705_mapsrc *src, struct o705_mapinfo *info);

/* Of n opened files, the smallest that covers the position: its index, or
 * -1. An entry that failed to open should have records == 0 (skipped). */
int o705_mapfile_pick(const struct o705_mapinfo *infos, uint32_t n, int32_t lat_e6, int32_t lon_e6);

/* Draw an opened file through the window of o705_map_set_view. segment is
 * called for each visible line piece, label for each place name inside the
 * window (text is ASCII, not NUL-terminated, valid during the call only).
 * Either callback may be NULL. 0, or negative as above (-8: no window set).
 * A file that lies outside the window is not read at all. */
int o705_mapfile_draw(const struct o705_mapsrc *src, const struct o705_mapinfo *info, void *ctx,
                      void (*segment)(void *ctx, uint8_t kind, int16_t x0, int16_t y0, int16_t x1, int16_t y1),
                      void (*label)(void *ctx, uint8_t kind, int16_t x, int16_t y, const uint8_t *text, uint8_t len));

#ifdef __cplusplus
}
#endif
#endif
