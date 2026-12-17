/* log_card.c: the log (log.h) to the SD card as it is written, so that a
 * battery pull or a hang does not take it with it.
 *
 *   \IC-705\LOG.TXT              the lines, as the console's "log" shows them
 *   \IC-705\LOG1.TXT .. LOG3.TXT  the ones before, LOG1 the newest
 *
 * The lines go in batches (every LOG_CARD_EVERY_MS, or LOG_CARD_BATCH
 * bytes), an E or W line at the next poll. When LOG.TXT would pass
 * LOG_CARD_FILE_MAX it becomes LOG1.TXT (LOG1 LOG2, LOG2 LOG3, LOG3 goes),
 * so the log never takes more than LOG_CARD_FILES * LOG_CARD_FILE_MAX.
 *
 * The ring in RAM keeps how far it has reached the card (log_saved), and a
 * restart that keeps the ring (the watchdog, a crash, "boot", the chip's
 * reset) goes on from there: BOOT.BIN writes what had not reached it before
 * it starts anything (log_card_save_all).
 *
 * A card that fails a write, or takes longer than LOG_CARD_TIMEOUT_MS for
 * one, stops the card log for the rest of the run (a W line in RAM says
 * why); nothing else is held up, the radio goes on. The card's own waits
 * all end (sd.c). Bytes that are not text are written as '.'.
 *
 * Only the card's owner calls these (BOOT.BIN; APP.BIN's remote task),
 * with the card open (ic705_dir). */
#ifndef LOG_CARD_H
#define LOG_CARD_H

#include <stdint.h>

#define LOG_CARD_FILES      4
#define LOG_CARD_FILE_MAX   (256u * 1024)
#define LOG_CARD_STEP       4096        /* bytes per write at most */
#define LOG_CARD_BATCH      2048        /* this much waiting: written */
#define LOG_CARD_EVERY_MS   10000       /* or this long after the last write */
#define LOG_CARD_URGENT_MS  250         /* an E or W line: written, but not more often */
#define LOG_CARD_TIMEOUT_MS 1500        /* a write slower than this: the card log stops */

extern const char *const log_card_names[LOG_CARD_FILES];

/* APP.BIN's card poll, with its clock in ms: a batch if one is due; 1 if
 * something was written, 0 if not, an E_ code if the card log just
 * stopped. At most LOG_CARD_STEP bytes per call. */
int log_card_poll(uint32_t now_ms);

/* All that has not reached the card, now, for at most @budget_ms (BOOT.BIN
 * at its start; APP.BIN before a restart or switching off): 0, or an E_
 * code (the card log has stopped). */
int log_card_save_all(uint32_t budget_ms);

/* 1 while the card log runs (it stops at a card error) */
int log_card_on(void);
/* "info": one line, where the card log stands */
void log_card_info(void);

/* the FAT date and time of the files; 0: a fixed date */
extern void (*log_card_stamp)(uint16_t *date, uint16_t *time);

#endif
