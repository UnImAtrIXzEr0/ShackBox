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

/* -- power. Nothing here measures watts well enough to control them (Po
 * is a meter made from FORL with the radio's own calibration), so the
 * ceiling is a point on the radio's calibrated drive table instead: the
 * table (radio.c CAL_POWER) holds the drive DAC values for RF POWER MIN,
 * 1, 5, 10, 25, 50 and 100 % and TUNE, each set at the factory to a
 * measured Po of 0.1 W .. 10 W (service manual 5-4). The ceiling is the
 * drive at TX_GUARD_POWER_MAX_PCT % on that table: 10 % is the point
 * adjusted to 1 W, a tenth of the calibrated 100 % (10 W) point's power.
 * The drive DAC is not linear in power, so this is NOT 10 % of the 100 %
 * DAC value. Every drive asked for, from RF POWER or by hand, is held at
 * or under it. Raise it one table point at a time, recompiling, as the
 * bench tests pass. */
#ifndef TX_GUARD_POWER_MAX_PCT
#define TX_GUARD_POWER_MAX_PCT 10
#endif
/* by hand ("tx bias", expert): at most this above the radio's own bias */
#define TX_GUARD_BIAS_MARGIN 0x10
/* RF POWER @pct held to 0..TX_GUARD_POWER_MAX_PCT */
int tx_guard_power(int pct);
/* the drive for @pct % on a group's table @t (8 points: MIN 1 5 10 25 50
 * 100 TUNE), straight lines between the points, MIN for 0 % (no ceiling) */
uint8_t tx_guard_drive_of(const uint8_t *t, int pct);
/* the drive to aim at: @by_hand (0..FF; -1 none) or @pct through @t,
 * never above the ceiling's drive on @t; 0 with no table (@t 0) */
uint8_t tx_guard_drive_target(const uint8_t *t, int pct, int by_hand);
/* the drive DAC one step from @now toward @target, as stock's (one step a
 * call, TX_SAFETY.md 1.1 step 8); down at once (less power is never the
 * danger) */
uint8_t tx_guard_slew(uint8_t now, uint8_t target);
/* the PA bias to use: the radio's @cal, or @by_hand (0..FF; -1 none) held
 * to cal + TX_GUARD_BIAS_MARGIN; 0 when cal is 0 (no PA on that group) */
uint8_t tx_guard_bias(uint8_t cal, int by_hand);
/* Expert mode: the console's raw "tx drive" and "tx bias" are taken only
 * while it is on. Set only from the local (USB) console, never saved, off
 * at power-on. @local: the command came from USB. 0 done, -1 refused. */
int tx_guard_set_expert(int on, int local);
int tx_guard_expert(void);

/* -- the screen: a new note since the last call (any task, one reader: the
 * gui task) copied into @out, 1; 0 none */
int tx_guard_note(char *out, int size);

/* the power-on state; also the tests' fresh start */
void tx_guard_init(void);

#endif
