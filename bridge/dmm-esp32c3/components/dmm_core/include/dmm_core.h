/*
 * dmm_core: portable part of the ShackBox BLE multimeter bridge.
 *
 * Meter frame decoders, the DMM1 line formatter, the reading hub (latest
 * reading, sequence number, stale timing) and the per-connection request
 * parser of the TCP server. Plain C99, no allocation, no floating point,
 * no platform calls: the same files build for the ESP32-C3 and on a PC.
 *
 * Every decoder takes untrusted bytes and must never read out of bounds or
 * crash; bad input gives a negative DMM_E_* code.
 *
 * Protocol facts and their sources: docs/PROVENANCE.md (repo root) and
 * bridge/dmm-esp32c3/README.md. None of this has been tested on a real
 * meter.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef DMM_CORE_H
#define DMM_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Reading ---------------------------------------------------------- */

typedef enum {
    DMM_FN_VDC = 0,
    DMM_FN_VAC,
    DMM_FN_ADC,
    DMM_FN_AAC,
    DMM_FN_OHM,
    DMM_FN_CAP,
    DMM_FN_HZ,
    DMM_FN_DUTY,
    DMM_FN_TEMPC,
    DMM_FN_TEMPF,
    DMM_FN_DIODE,
    DMM_FN_CONT,
    DMM_FN_NCV,
    DMM_FN_OTHER,
    DMM_FN_COUNT
} dmm_fn_t;

/* Base unit; the SI prefix is kept separately as a power of ten. */
typedef enum {
    DMM_BASE_NONE = 0, /* hFE, NCV, ...: no unit the DMM1 line can carry */
    DMM_BASE_V,
    DMM_BASE_A,
    DMM_BASE_OHM,
    DMM_BASE_FARAD,
    DMM_BASE_HZ,
    DMM_BASE_PCT,
    DMM_BASE_DEGC,
    DMM_BASE_DEGF
} dmm_base_t;

#define DMM_F_AUTO   0x01u
#define DMM_F_HOLD   0x02u
#define DMM_F_REL    0x04u
#define DMM_F_MIN    0x08u
#define DMM_F_MAX    0x10u
#define DMM_F_LOWBAT 0x20u

typedef struct {
    dmm_fn_t fn;
    dmm_base_t base;
    int8_t exp10;      /* SI prefix as a power of ten: -12, -9, ..., 9 */
    uint8_t overload;  /* 1: display shows OL (mant/decimals unused) */
    int32_t mant;      /* displayed digits as a signed integer */
    uint8_t decimals;  /* digits after the decimal point */
    uint8_t flags;     /* DMM_F_* */
} dmm_reading_t;

/* Error codes (all negative). */
#define DMM_OK            0
#define DMM_E_LEN        -1 /* wrong frame length */
#define DMM_E_HEADER     -2 /* wrong sync/header bytes */
#define DMM_E_CHECKSUM   -3
#define DMM_E_FIELD      -4 /* a field holds a value the decoder does not know */
#define DMM_E_UNSUPPORTED -5 /* valid frame of a kind we do not decode */
#define DMM_E_ARG        -6 /* NULL pointer */

typedef enum {
    DMM_FAM_UNKNOWN = 0,
    DMM_FAM_OWON_PLUS, /* B35T+, B41T+, OW18E, CM2100B: 6-byte frames */
    DMM_FAM_OWON_OLD,  /* B35/B35T before mid-2017: 14-byte text frames */
    DMM_FAM_BDM,       /* Aneng/BSIDE/ZOYI "BDM": 11-byte XOR'd LCD map */
    DMM_FAM_UNIT       /* UNI-T UT60BT/UT161: AB CD framed, needs handshake */
} dmm_family_t;

/* ---- Decoders --------------------------------------------------------- */

int dmm_decode_owon_plus(const uint8_t *f, size_t n, dmm_reading_t *r);
int dmm_decode_owon_old(const uint8_t *f, size_t n, dmm_reading_t *r);
int dmm_decode_bdm(const uint8_t *f, size_t n, dmm_reading_t *r);
/* One complete 19-byte UNI-T measurement frame (checksum is checked). */
int dmm_decode_unit(const uint8_t *f, size_t n, dmm_reading_t *r);

/*
 * Decode one notification. fam: the family if known (UNI-T must be given),
 * or DMM_FAM_UNKNOWN to pick by length for the 0xFFF0 meters
 * (6 -> OWON+, 11 -> BDM, 14 -> old OWON). *found (may be NULL) gets the
 * family actually used.
 */
int dmm_decode(dmm_family_t fam, const uint8_t *f, size_t n, dmm_reading_t *r,
               dmm_family_t *found);

/* Descramble an 11-byte BDM frame (exposed for tests and tools). */
void dmm_bdm_descramble(const uint8_t in[11], uint8_t out[11]);

/* ---- UNI-T framing and handshake ---------------------------------------- */

#define DMM_UNIT_CMD_GET_NAME 0x5Fu
#define DMM_UNIT_CMD_GET_DATA 0x5Du
#define DMM_UNIT_DATA_LEN 19u

/* Build `AB CD 03 cmd 01 chk` (6 bytes, 16-bit BE byte sum). Returns 6. */
size_t dmm_unit_cmd(uint8_t cmd, uint8_t out[6]);

typedef enum {
    DMM_UNIT_DATA = 1, /* 19-byte measurement frame */
    DMM_UNIT_OTHER     /* any other valid frame (e.g. the name reply) */
} dmm_unit_kind_t;

#define DMM_UNIT_RX_CAP 64u
typedef struct {
    uint8_t buf[DMM_UNIT_RX_CAP];
    size_t len;
} dmm_unit_rx_t;

typedef void (*dmm_unit_frame_cb)(void *ctx, dmm_unit_kind_t kind,
                                  const uint8_t *frame, size_t n);

void dmm_unit_rx_init(dmm_unit_rx_t *rx);
/* Feed notification bytes; calls cb once per complete checksummed frame.
 * Garbage and bad frames are skipped (resync on the next AB CD). */
void dmm_unit_rx_feed(dmm_unit_rx_t *rx, const uint8_t *data, size_t n,
                      dmm_unit_frame_cb cb, void *ctx);

typedef enum {
    DMM_HS_IDLE = 0,
    DMM_HS_WAIT_NAME,
    DMM_HS_WAIT_DATA,
    DMM_HS_STREAMING,
    DMM_HS_FAILED
} dmm_hs_state_t;

typedef enum {
    DMM_HS_ACT_NONE = 0,
    DMM_HS_ACT_SEND_NAME, /* write GET-NAME */
    DMM_HS_ACT_SEND_DATA, /* write GET-DATA */
    DMM_HS_ACT_GIVE_UP    /* disconnect and start over */
} dmm_hs_action_t;

#define DMM_HS_NAME_TIMEOUT_MS 1500u
#define DMM_HS_NAME_TRIES 3u
#define DMM_HS_DATA_TIMEOUT_MS 700u
#define DMM_HS_DATA_TRIES 5u
#define DMM_HS_RESEND_IDLE_MS 3000u

typedef struct {
    dmm_hs_state_t state;
    uint8_t tries;
    uint32_t since;
} dmm_unit_hs_t;

void dmm_unit_hs_init(dmm_unit_hs_t *hs);
dmm_hs_action_t dmm_unit_hs_start(dmm_unit_hs_t *hs, uint32_t now_ms);
dmm_hs_action_t dmm_unit_hs_frame(dmm_unit_hs_t *hs, dmm_unit_kind_t kind,
                                  uint32_t now_ms);
dmm_hs_action_t dmm_unit_hs_tick(dmm_unit_hs_t *hs, uint32_t now_ms);

/* ---- DMM1 line ---------------------------------------------------------- */

#define DMM_LINE_MAX 120u    /* bytes including the '\n' */
#define DMM_NAME_MAX 12u     /* meter name characters kept */
#define DMM_STALE_MS 3000u

typedef enum { DMM_WHY_NO_METER = 0, DMM_WHY_STALE, DMM_WHY_ERROR } dmm_why_t;

const char *dmm_fn_name(dmm_fn_t fn);
/* Unit text for the DMM1 line after rescaling the reading to a unit the
 * line allows (may change r->decimals/mant). NULL if not representable. */
const char *dmm_normalize_unit(dmm_reading_t *r);

/* Write a complete line with '\n' and a terminating NUL. Returns the line
 * length (without NUL), or 0 if it cannot be represented or does not fit
 * (in that case buf holds an empty string if cap > 0). */
size_t dmm_format_ok(uint32_t seq, const char *meter, const dmm_reading_t *r,
                     char *buf, size_t cap);
size_t dmm_format_fail(uint32_t seq, dmm_why_t why, char *buf, size_t cap);

/* ---- Hub: latest reading and its age ------------------------------------ */

typedef struct {
    uint32_t seq;        /* count of good readings since start */
    uint32_t last_ms;    /* time of the last notification (or of connect) */
    uint8_t connected;
    uint8_t have;        /* a notification arrived since connect */
    uint8_t bad;         /* the last notification failed to decode */
    char name[DMM_NAME_MAX + 1];
    dmm_reading_t rd;
} dmm_hub_t;

size_t dmm_hub_sizeof(void);
void dmm_hub_init(dmm_hub_t *h);
/* name: advertised name or NULL; it is sanitised to [A-Za-z0-9._+-]. */
void dmm_hub_connected(dmm_hub_t *h, const char *name, uint32_t now_ms);
void dmm_hub_disconnected(dmm_hub_t *h);
void dmm_hub_reading(dmm_hub_t *h, const dmm_reading_t *r, uint32_t now_ms);
void dmm_hub_bad_frame(dmm_hub_t *h, uint32_t now_ms);
/* Decode and store one notification. Returns the decoder's result. */
int dmm_hub_frame(dmm_hub_t *h, dmm_family_t fam, const uint8_t *f, size_t n,
                  uint32_t now_ms);
/* The answer to "R" at now_ms. Returns its length, 0 only if cap is too
 * small (cap >= DMM_LINE_MAX + 1 always works). */
size_t dmm_hub_line(const dmm_hub_t *h, uint32_t now_ms, char *buf,
                    size_t cap);

/* ---- TCP connection: request parser -------------------------------------- */

#define DMM_REQ_MAX 31u
typedef struct {
    char line[DMM_REQ_MAX + 1];
    uint8_t len;
    uint8_t discarding; /* overlong line: drop until '\n' */
} dmm_conn_t;

size_t dmm_conn_sizeof(void);
void dmm_conn_init(dmm_conn_t *c);
/*
 * Feed bytes received on one connection. For each complete "R" line
 * ("R\n" or "R\r\n") the hub's current answer is appended to out. Other
 * lines are ignored. Stops early when out has less than DMM_LINE_MAX + 1
 * bytes left; *consumed (may be NULL) says how much input was used, so the
 * caller sends out and feeds the rest. Returns the bytes written to out
 * (not NUL-terminated).
 */
size_t dmm_conn_feed(dmm_conn_t *c, const dmm_hub_t *h, uint32_t now_ms,
                     const uint8_t *in, size_t n, char *out, size_t cap,
                     size_t *consumed);

#ifdef __cplusplus
}
#endif

#endif /* DMM_CORE_H */
