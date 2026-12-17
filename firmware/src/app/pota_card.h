/* MENU > DIGITAL > POTA's contacts, spots and self-spot queue, between
 * the page (the GUI task) and the card (the remote task, its owner):
 * pota_card.c. The logic is pota.c and pota_spot.c.
 *
 * Where the files go: POTA_DIR and the files' names are in fs/sd_paths.h
 * with the card's other names; POTA_CARD_DIR_TEXT (below) is the folder
 * for the screen. Today that is \IC-705\POTA, beside the other logs
 * (\IC-705\LOG.TXT, CALLLOG.BIN); when it moves to \SHACKBOX, only those
 * names and the remote task's ic705_dir change. Each contact is added to its file as it is
 * logged (A<yymmdd><k>.ADI an activation, H<yymmdd>.ADI the day's hunted
 * contacts: pota.h), so a power cut loses at most the one being written.
 *
 * The page asks; the remote task does it at its next turn (pota_card_poll,
 * from app/main.c's card_poll). Every function but pota_card_poll is for
 * the GUI task.
 *
 * RAM: the contacts kept (POTA_LOG_N) and the spot list are taken from
 * the heap when the page opens (pota_card_open, page_mem_take) and given
 * back when it closes; while it is closed only the contacts still to be
 * written (POTA_CARD_PEND) and the self-spots to queue stay, so they still
 * reach the card. Without the page open, the functions below answer
 * "none" (no contacts, no spots, 0 counted) and logging is refused. */
#ifndef POTA_CARD_H
#define POTA_CARD_H

#include <stdint.h>
#include "pota.h"
#include "pota_spot.h"

#define POTA_CARD_DIR_TEXT SDP_IN_OLD(POTA_DIR)
#define POTA_CARD_PEND     8            /* contacts waiting for the card at most */
#define POTA_SPOT_FILE_MAX (64 * 1024)  /* a spot list read at most (the rest left) */
#define POTA_ADIF_FILE_MAX (48 * 1024)  /* an ADIF file read at most */

/* the page's lists from the heap: 0, or -1 no room (the page says
 * HEAP_NO_ROOM and does nothing else); pota_card_close gives them back */
int pota_card_open(void);
void pota_card_close(void);
int pota_card_is_open(void);

/* the contacts of UTC day @date (YYYYMMDD) read again from the card, the
 * ones in RAM replaced by them (and those not yet written) */
void pota_card_load(uint32_t date);
/* contact @q kept and written to its file, with @my_call (STATION_CALLSIGN,
 * may be ""): 0; -1 the page is not open, or the RAM list or the card's
 * queue is full; -2 not a contact (pota_qso_ok) */
int pota_card_log(const struct pota_qso *q, const char *my_call);
/* pota.h's count and dupe check on the contacts kept */
int pota_card_count(int prog, const char *ref, uint32_t date);
int pota_card_dupe(int prog, const struct pota_qso *q);
/* contact @i, 0 the newest, into *@q: 1, or 0 none */
int pota_card_recent(int i, struct pota_qso *q);
/* a self-spot added to the queue file (POTA_QUEUE_FILE): 0, -1 full or bad */
int pota_card_queue(const struct pota_selfspot *s);

/* the spot list of @prog read from the card (POTASPOT.JSN, SOTASPOT.JSN) */
void pota_card_spots_ask(int prog);
enum { POTA_SPOTS_NONE, POTA_SPOTS_READING, POTA_SPOTS_OK, POTA_SPOTS_NOCARD, POTA_SPOTS_NOFILE,
       POTA_SPOTS_NOMEM };
/* the list's state (POTA_SPOTS_*), its length into *@n, and whether its
 * text was damaged after them into *@bad */
int pota_card_spots(int *n, int *bad);
/* spot @i (0 the newest) into *@out: 1, or 0 none */
int pota_card_spot(int i, struct pota_spot *out);

/* changes with every change above, for the page to redraw */
uint32_t pota_card_seq(void);
/* the last thing to tell (a card error, what was written), "" none */
void pota_card_note(char *out, int size);

/* the remote task, as the card's owner */
void pota_card_poll(void);

#endif
