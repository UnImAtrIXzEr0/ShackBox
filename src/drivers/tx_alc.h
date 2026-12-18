/* A software ALC for SSB (tx_alc.c): the structure only, OFF in this
 * build (TX_ALC_LOOP 0), because its feedback is not measured yet.
 *
 * What there is: the radio's analog ALC holds the RF power near RF
 * POWER once the transmit IF's |z| is over about 0.03 of full scale
 * (docs/ic705/DSP.md, "Transmit from our SHARC program": UHF and VHF, RF
 * POWER 10 % only), and the sub-CPU's ALCL reading shows it working:
 * 142 at rest, 1023 in the ALC, read every ~100 ms while transmitting,
 * scaled by the radio's own calibration (radio_tx_alc_pct: 0..100, 50 at
 * the calibration's B point). Our SHARC's SSB limiter keeps |z| at 0.03
 * (txlim.h LIM_CEIL), so speech should never reach the analog ALC; the
 * loop would only catch it if that ceiling is wrong on a band.
 *
 * The loop, once measured: every ALCL reading while transmitting SSB,
 * the trim (the SHARC's 6A 01 word, dsp/txcomp.h, a gain of at most 1
 * after the limiter) steps down TX_ALC_DOWN while the meter is over
 * TX_ALC_HIGH %, and back up TX_ALC_UP while under TX_ALC_LOW %, never
 * under TX_ALC_FLOOR, never over 1; from 1 at every key-up. It can only
 * ever lower the level, under the limiter and under the power ceiling.
 *
 * Before TX_ALC_LOOP may be 1 (docs/HF_TX.md, the bench):
 *   - ALCL against the IF level on HF (7 and 14 MHz) at 1, 10 and 50 %
 *     RF POWER, with the 7E 01 test tone stepped through 0.01..0.06:
 *     where it leaves its rest value, and the meter's % there;
 *   - how late ALCL follows a step (the sub-CPU's answer is asked every
 *     100 ms: radio.c), so the loop's step sizes do not oscillate;
 *   - the HF group's ALC calibration (EEPROM 0x3FD87 + 4g) is present
 *     on Bruce's radio (radio_tx_alc_pct gives -1 without it: the loop
 *     then does nothing).
 * No host test can stand in for those. */
#ifndef TX_ALC_H
#define TX_ALC_H

#ifndef TX_ALC_LOOP
#define TX_ALC_LOOP 0                   /* OFF: nothing calls tx_alc_step */
#endif
#define TX_ALC_ONE   32768              /* the trim's 1 (Q15) */
#define TX_ALC_FLOOR 8192               /* -12 dB at most */
#define TX_ALC_HIGH  60                 /* ALC meter %: over it, down */
#define TX_ALC_LOW   30                 /* under it, back up */
#define TX_ALC_DOWN  29205              /* x this / 32768: -1 dB a reading */
#define TX_ALC_UP    33163              /* +0.1 dB a reading */

/* the trim for the next reading from the trim @q (Q15) and the ALC meter
 * @alc_pct (radio_tx_alc_pct: 0..100, -1 not known: no change) */
int tx_alc_step(int q, int alc_pct);

#endif
