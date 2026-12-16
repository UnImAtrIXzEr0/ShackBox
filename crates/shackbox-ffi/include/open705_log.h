/* QSO log for Open705 (shackbox-modes, crates/logbook and
 * crates/shackbox-ffi/src/log_if.rs). 256 contacts in RAM; the ARM side
 * appends each ADIF record to a file on the card as it is made and reloads
 * the file at start. Dates are UTC YYYYMMDD, times UTC HHMMSS, frequency in
 * Hz: no floating point. Integers and pointers only. */
#ifndef OPEN705_LOG_H
#define OPEN705_LOG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Strings may be NULL (left empty). */
struct o705_log_entry {
    const char *call;
    uint32_t    date;        /* YYYYMMDD */
    uint32_t    time;        /* HHMMSS */
    uint32_t    freq_hz;
    const char *mode;        /* "CW", "SSB", "FM", "FT8", "WSPR", ... */
    const char *rst_sent;
    const char *rst_rcvd;
    const char *name;
    const char *grid;
    const char *my_park;     /* our park when activating, "K-1234" */
    const char *their_park;  /* their park, for park to park */
};

void o705_log_set_call(const char *call);   /* our call, written into every record */
void o705_log_clear(void);                  /* RAM only; the file is not touched */

/* 0, or -1 bad call, -2 bad date, -3 bad time, -4 no mode, -5 log full.
 * A dupe is added (it happened): ask o705_log_is_dupe first to warn. */
int  o705_log_add(const struct o705_log_entry *e);
int  o705_log_is_dupe(const char *call, uint32_t date, uint32_t freq_hz, const char *mode);
int  o705_log_count(void);
/* Contacts that count for a POTA activation (each call, band, kind of mode once). */
int  o705_log_unique(uint32_t date, const char *park);

/* ADIF out: header once at the top of a new file, then each record as it is
 * made (500 bytes is always enough). Bytes written, or -1. */
int  o705_log_header(uint8_t *out, uint32_t cap);
int  o705_log_record(uint32_t index, uint8_t *out, uint32_t cap);
/* ADIF in: returns how many valid records were added. */
int  o705_log_load(const uint8_t *data, uint32_t len);

#ifdef __cplusplus
}
#endif
#endif
