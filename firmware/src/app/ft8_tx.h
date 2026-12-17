/* FT8 transmit (ft8_tx.c): calling CQ and answering, one contact at a
 * time, with shackbox-modes' contact sequencer (include/shackbox_ft8q.h)
 * and its transmitter (shackbox_ft8.h, as the digital mode dv_ft8 in the
 * voc task: app/voc_cmd.c).
 *
 * NOT BENCH-TESTED. Locked at every start: nothing is sent until the
 * console's "ft8 unlock" (not saved). Check power, the tones and the
 * spectrum at low power into a dummy load before it goes on an antenna.
 *
 * How it sends: in USB the SHARC is told to use the digital modes' FM
 * modulator (radio.c radio_tx_digital: the 74 word), which puts the
 * carrier at the dial plus the transmitter's frequency, Gaussian-smoothed
 * tones 6.25 Hz apart from the TX offset: the same signal USB with those
 * audio tones makes. The transmitter is keyed (radio_want_tx) 0.4 s into
 * our slot and let go once the 79 symbols are out.
 *
 * Who does what: the gui task asks (CQ, answer, stop) and keys at the
 * slot's start (ft8_tx_poll, often); the ft8 task (ft8_rx.c) runs the
 * sequencer: the requests, then each slot's decodes (ft8_tx_heard), and
 * says what to send in which slot. */
#ifndef FT8_TX_H
#define FT8_TX_H

#include <stdint.h>
#include "ft8_slot.h"

#define FT8_CALL_MAX  11
#define FT8_TX_HZ_DEF 1500              /* the TX offset: the lowest tone's audio Hz */

/* the gui task */
int ft8_tx_cq(void);                    /* 0; -1 locked or no call set (a note says) */
int ft8_tx_answer(const struct ft8_line *l);
void ft8_tx_stop(void);                 /* the contact dropped, the transmitter off */
void ft8_tx_poll(void);                 /* often: keys and lets go the transmitter */
int ft8_tx_locked(void);
int ft8_tx_offset(void);                /* Hz */
void ft8_tx_set_offset(int hz);         /* 300..2600 */
/* a line for the page: what it is doing ("TX locked", "CQ W1ABC FN42 in
 * 41:15", "sending R-07") */
void ft8_tx_status(char *out, int size);
int ft8_tx_on_air(void);                /* transmitting now */

/* the ft8 task */
void ft8_tx_work(void);                 /* the gui's requests to the sequencer */
int ft8_tx_hurry(void);                 /* a contact on: decode early (13.2 s) */
int ft8_tx_ours(uint32_t slot_s);       /* the slot is one we send in: no decode */
/* the decodes of slot @slot_s (not ours), each in turn, then done */
void ft8_tx_heard(const char *text, int snr_db);
void ft8_tx_heard_done(uint32_t slot_s);

/* the voc task: the mode to run while keyed for FT8 (0: none) */
struct dv_mode;
const struct dv_mode *ft8_tx_mode(void);

/* the console: "ft8 [call CALL|grid GRID|unlock|lock|offset HZ]" */
int ft8_cmd(int argc, char **argv);

#endif
