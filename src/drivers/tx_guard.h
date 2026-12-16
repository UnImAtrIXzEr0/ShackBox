/* Transmit safeguards (tx_guard.c): the decisions only, no hardware, so
 * they run under the host tests (tests/test_tx_guard.c). radio.c asks
 * before it keys and while it transmits, and does what the answer says.
 * docs/TX_SAFETY.md (open705-modes) is the audit this follows.
 *
 * Who calls what:
 *   the radio task (radio.c tx_poll)    tx_guard_may_key, before keying
 *   the gui task                         tx_guard_note, for the screen
 *
 * The band plan is a programmer's reading of 47 CFR 97.301 and 97.303
 * (eCFR, 2026-12-01; open705-modes docs/PART97.md), NOT legal advice and
 * not checked by anyone licensed to give it. It knows nothing of the
 * operator's licence class or of the band segments by emission
 * (97.305): it only keeps the whole emission inside a US amateur
 * allocation the IC-705 can transmit on. */
#ifndef TX_GUARD_H
#define TX_GUARD_H

#include <stdint.h>

/* why transmit was refused or stopped; TXG_OK it was not */
enum tx_guard_why {
    TXG_OK,
    TXG_OUT_OF_BAND,                    /* the emission not inside an allocation */
    TXG_NO_MODE,                        /* a mode that never transmits (WFM) */
    TXG_LOCKED,                         /* a feature that is locked until bench-checked */
    TXG_WHY_N
};
/* "outside the amateur band" and so on, for the log and the screen */
const char *tx_guard_why_text(int why);

/* -- the band plan */
struct tx_guard_band {
    uint32_t lo, hi;                    /* Hz, both inside */
    const char *name;
};
extern const struct tx_guard_band tx_guard_bands[];
extern const int tx_guard_n_bands;

/* 70 cm from 420 MHz: 97.303(m)(1) takes 420-430 MHz away north of Line A
 * (near the Canadian border), so the plan starts at 430 unless this is 1
 * (an operator known to be south of Line A) */
#ifndef TX_GUARD_70CM_FROM_420
#define TX_GUARD_70CM_FROM_420 0
#endif
/* The transmit IF's sideband was checked on V/UHF only (dsp/tx.c: "Not
 * checked on HF"). Until it is, an SSB or digital emission below 30 MHz
 * must fit on BOTH sides of the carrier, so a wrong sideband still stays
 * inside the band. Set 1 once the HF bench test shows USB above the
 * carrier. */
#ifndef TX_GUARD_HF_SIDEBAND_CHECKED
#define TX_GUARD_HF_SIDEBAND_CHECKED 0
#endif

/* Where the emission of @mode (radio.h RADIO_*) at @hz lies, Hz from @hz:
 * *lo <= 0 <= *hi. @digital: the digital modes' modulator in a non-DV
 * mode (radio_tx_digital: FT8). 0, or -1 for a mode with no transmit. */
int tx_guard_emission(int mode, int digital, uint32_t hz, int32_t *lo, int32_t *hi);
/* the allocation holding all of @lo..@hi Hz: its index in tx_guard_bands,
 * -1 none */
int tx_guard_band_of(uint32_t lo, uint32_t hi);
/* TXG_OK if @mode at @hz may transmit as far as the band plan goes, else
 * TXG_OUT_OF_BAND or TXG_NO_MODE */
int tx_guard_freq(uint32_t hz, int mode, int digital);

/* -- keying */
enum tx_guard_src {
    TXG_SRC_MIC,                        /* the microphone's PTT */
    TXG_SRC_BT,                         /* a Bluetooth headset's PTT */
    TXG_SRC_ASKED,                      /* radio_want_tx: console "tx on", FT8 */
};
/* The radio task, before it keys: TXG_OK, or why not (also made the
 * screen's note) */
int tx_guard_may_key(int src, uint32_t hz, int mode, int digital);
/* the screen's AUTO TUNE, XFC, VOX: always TXG_LOCKED until they exist and
 * are bench-checked (the note is made); @what names it */
int tx_guard_feature(const char *what);

/* -- the screen: a new note since the last call (any task, one reader: the
 * gui task) copied into @out, 1; 0 none */
int tx_guard_note(char *out, int size);

/* the power-on state; also the tests' fresh start */
void tx_guard_init(void);

#endif
