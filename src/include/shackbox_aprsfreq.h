/* Frequencies in APRS packets ("QSY from beacons") for ShackBox
 * (shackbox-modes, crates/aprs/src/freq.rs and
 * crates/shackbox-ffi/src/aprsfreq_if.rs), per WB4APR's APRS frequency
 * spec: FFF.FFFMHz in position/object comments and status text, frequency
 * objects (name FFF.FF-xy), tone/DCS/1750/offset/range/alternate receive
 * and D-STAR fields, microwave letter forms, and "QSY FFF.FFFMHz!?."
 * messages. Read only: tuning is the screen's choice and nothing here
 * touches transmit. PC-tested only.
 * Integers and pointers only. */
#ifndef SHACKBOX_APRSFREQ_H
#define SHACKBOX_APRSFREQ_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SBX_AFREQ_COMMENT 1
#define SBX_AFREQ_OBJECT  2
#define SBX_AFREQ_STATUS  3
#define SBX_AFREQ_QSY     4

struct sbx_aprs_freq {
    int32_t  source;        /* SBX_AFREQ_* */
    int32_t  qsy_mode;      /* QSY: 1 now, 2 ask, 3 on TUNE */
    uint32_t khz;           /* operating / repeater output frequency */
    uint32_t rx_khz;        /* alternate receive frequency, 0 none */
    int32_t  tone_kind;     /* 0 none, 1 CTCSS, 2 DCS, 3 1750 burst, 4 off */
    int32_t  tone;          /* CTCSS in 0.1 Hz, or DCS code */
    int32_t  narrow;
    int32_t  offset_known;  /* 0: use the region's standard offset */
    int32_t  offset_khz;    /* 0 with offset_known: forced simplex */
    int32_t  range;         /* 0 none */
    int32_t  range_km;      /* 1 km, 0 miles */
    int32_t  dstar;
    char     name[10];      /* object name or QSY addressee */
    char     dstar_rpt[9];  /* D-STAR access repeater, "" none */
    uint8_t  _pad;
};

/* dst: AX.25 destination ("APRS", or the Mic-E latitude call), may be NULL
 * for non-Mic-E packets; info/n: the information field. Returns
 * SBX_AFREQ_* and fills out, or 0 when the packet has no frequency. */
int sbx_aprs_freq(const char *dst, const uint8_t *info, int n, struct sbx_aprs_freq *out);

#ifdef __cplusplus
}
#endif

#endif
