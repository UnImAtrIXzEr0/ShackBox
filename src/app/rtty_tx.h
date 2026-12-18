/* RTTY transmit (rtty_tx.c): a line of text as FSK on HF, with
 * shackbox-modes' transmitter (shackbox_rtty.h sbx_rtty_tx_*) run by the
 * voc task as the digital mode dv_rtty, the way FT8 is sent (ft8_tx.h).
 *
 * NOT BENCH-TESTED (docs/HF_TX_RTTY.md has the checklist).
 *
 * How it sends: the SHARC uses the digital modes' modulator (radio.c
 * radio_tx_digital: the 74 word), which puts the carrier at the dial plus
 * the transmitter's frequency. That is the signal that USB with the
 * page's mark and space as audio tones would make; in LSB the
 * frequencies are negated here, so mark and space fall below the dial as
 * LSB would put them. The tones and the speed are the RTTY page's: mark,
 * shift, baud, reverse.
 *
 * The one way in: rtty_tx_send() (the gui task: the RTTY page's TX line).
 * It asks tx_guard first (Transmit OFF refuses, TXG_TX_OFF, before
 * anything is queued), queues the text, then asks for the transmission by
 * radio_tx_ask(RTTY_TX_ASK_S, TXG_SRC_RTTY) only. So the switch, the band
 * plan, the power ceiling, the SWR trip and fold-back, the time-out timer,
 * RTTY's own limits (tx_guard_rules) and the watchdog all hold. The
 * transmission ends when the text is out (the voc task's radio_tx_hold
 * drops), at RTTY_TX_ASK_S at the latest, or with Transmit turned OFF. */
#ifndef RTTY_TX_H
#define RTTY_TX_H

#include <stdint.h>

#define RTTY_TX_TEXT  64                /* a line's bytes, its NUL counted: about 11 s at 45.45 bd */
#define RTTY_TX_ASK_S 30                /* the most radio.c gives a request */
#define RTTY_TX_HF_TOP 30000000u        /* HF only, below this: tx_guard checks both sidebands there */

/* The gui task: send @text (Baudot's characters: the rest dropped) with
 * the page's @baud (code 0..3), @mark Hz, @shift Hz, @reverse, at @hz in
 * @mode (the radio's now). TXG_OK: queued and asked for (tx_guard may
 * still refuse; its note says why); else why not, nothing queued:
 *   TXG_TX_OFF      SET > Function > Transmit is OFF (checked first)
 *   TXG_NO_MODE     not USB or LSB
 *   TXG_OUT_OF_BAND not HF (RTTY_TX_HF_TOP)
 *   TXG_LOCKED      empty, too long, a bad setting, or a transmission
 *                   (this one, FT8's, any) on or waiting */
int rtty_tx_send(const char *text, int baud, int mark, int shift, int reverse, uint32_t hz, int mode);
/* the gui task, often: ends the transmission when the text is out */
void rtty_tx_poll(void);
int rtty_tx_on_air(void);               /* keyed for RTTY, or waiting to be */
/* the gui task: end it now (the page closed: nobody left to poll) */
void rtty_tx_stop(void);

/* the voc task: the mode to run while keyed for RTTY (0: none) */
struct dv_mode;
const struct dv_mode *rtty_tx_mode(void);

#endif
