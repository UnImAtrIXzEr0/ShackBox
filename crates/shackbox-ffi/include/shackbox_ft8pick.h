/* FT8 caller selection for ShackBox (shackbox-modes, crates/ft8/src/pick.rs
 * and crates/shackbox-ffi/src/ft8pick_if.rs). After a slot, add its
 * decodes, then ask which to act on: stations calling us first (the
 * strongest), else a CQ (not ourselves, not hashed, not a dupe on this band
 * and mode per the worked callback, not below the SNR floor; CQ DX and
 * other directed CQs only if allowed), scored by SNR + 10 for a new call +
 * 20 for a new grid. Answer in the parity opposite to his (tx_odd). Also a
 * clear transmit audio frequency. Suggests only: transmitting stays behind
 * the transmit switch, power cap and watchdog. PC-tested only.
 * Integers and pointers only; one task. */
#ifndef SHACKBOX_FT8PICK_H
#define SHACKBOX_FT8PICK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SBX_FT8PICK_CQ       1   /* answer CQs */
#define SBX_FT8PICK_DX       2   /* answer CQ DX (only if we are DX for him) */
#define SBX_FT8PICK_DIRECTED 4   /* answer CQ POTA, CQ NA, CQ 123 ... */

#define SBX_FT8PICK_CALLING_ME 1
#define SBX_FT8PICK_KIND_CQ    2

struct sbx_ft8pick_choice {
    int32_t index;    /* in the order added */
    int32_t kind;     /* SBX_FT8PICK_CALLING_ME or SBX_FT8PICK_KIND_CQ */
    int32_t snr_db;
    int32_t tx_odd;   /* 1: transmit in odd slots */
    int32_t score;
    char    call[16];
    char    grid[8];  /* "" when none */
};

/* Bits: 1 call worked on this band and mode, 2 call worked ever,
 * 4 grid worked on this band. grid is "" when the CQ had none. */
typedef int (*sbx_ft8pick_worked_fn)(void *ctx, const char *call, const char *grid);

void sbx_ft8pick_clear(void);
int  sbx_ft8pick_add(const char *text, int snr_db, int freq_hz, int odd);  /* 0, or -1 (64 max) */
int  sbx_ft8pick_choose(const char *me, int min_snr_db, int flags, sbx_ft8pick_worked_fn worked,
                        void *ctx, struct sbx_ft8pick_choice *out);         /* 1 chosen, 0 none */
int  sbx_ft8pick_clear_freq(int lo_hz, int hi_hz, int guard_hz);            /* Hz, or -1 */

#ifdef __cplusplus
}
#endif

#endif
