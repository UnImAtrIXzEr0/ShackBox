/* GPS track logger for ShackBox (shackbox-modes, crates/track and
 * crates/shackbox-ffi/src/track_if.rs). Offer every GPS fix; a fix is kept
 * when the radio moved 25 m (settable), turned 20 degrees while moving, or
 * every 5 minutes while parked (GPS jitter is not logged), and its text is
 * returned for appending to the track file: a CSV line (a power cut loses
 * at most the last line) or a GPX 1.1 track point (a gap over 10 minutes
 * starts a new segment; write sbx_track_end before closing the file).
 * Coordinates in 1e-7 degree, time in UTC seconds since 1970.
 * PC-tested only. Integers and pointers only; one task. */
#ifndef SHACKBOX_TRACK_H
#define SHACKBOX_TRACK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Each argument < 0 takes the default (25 m, 300 s, 20 deg, 600 s). */
void sbx_track_init(int min_dist_m, int max_gap_s, int turn_deg, int segment_gap_s);
/* gpx 1: GPX header (name may be NULL); 0: the CSV header line. */
int  sbx_track_begin(int gpx, const char *name, uint8_t *out, int cap);
/* Returns the bytes to append, 0 if the fix was not kept, -1 if out is
 * too small. course_cdeg -1 = unknown. */
int  sbx_track_offer(uint32_t t, int32_t lat_e7, int32_t lon_e7, int has_alt, int32_t alt_dm,
                     uint32_t speed_cms, int course_cdeg, int gpx, uint8_t *out, int cap);
int  sbx_track_end(int gpx, uint8_t *out, int cap);   /* GPX closing tags; 0 for CSV */
void sbx_track_counts(uint32_t *offered, uint32_t *kept);

#ifdef __cplusplus
}
#endif

#endif
