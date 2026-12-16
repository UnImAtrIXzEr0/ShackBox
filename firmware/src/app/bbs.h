/* The packet BBS (bbs.c): open705-modes' personal mailbox on an AX.25
 * link (include/open705_bbs.h), receive side only for now.
 *
 * Nothing runs until the BBS page (bbs_ui.h) is first opened: no memory,
 * no card access, no listener. bbs_start() then takes its memory (once,
 * kept until power-off), asks the task that owns the card to read
 * \IC-705\BBS\ (bbs_msg.h, bbs_card.h) and puts the monitor on the APRS
 * receive path (aprs_rx.h: the same task, modem and audio feed, as a
 * user of its own, APRS_RX_BBS, so neither page stops the other).
 *
 * TRANSMIT IS LOCKED (BBS_TX_LOCKED): the BBS is never enabled, and
 * nothing here calls o705_bbs_enable, o705_bbs_poll, o705_ax25_* or
 * o705_axsw_* (so the link has no call, does not listen and queues
 * nothing), o705_aprs_send_*, o705_aprs_tx_* or o705_aprs_tx_pending (the
 * only way a frame reaches the modulator), or any radio_tx/keying; no
 * o705_bbs_* at all (only its message type is used): the band lock is
 * the library's default list copied (bbs_band_allowed, bbs_mon.h: the
 * library's BBS does not fit in RAM yet), and the card store
 * (bbs_store()) is ready for o705_bbs_set_store() but not given. Until
 * the bench check the page shows what the BBS WOULD do: the connect
 * requests to our call it would have answered.
 *
 * Who calls what: the aprs task the listener (frames, the band lock, the
 * library's store); the remote task bbs_card_poll (the card's owner); the
 * GUI and Wi-Fi tasks the rest. One mutex over the state, never held
 * across card or library work. */
#ifndef BBS_H
#define BBS_H

#include <stdint.h>
#include "bbs_mon.h"
#include "settings.h"

#define BBS_TX_LOCKED 1                 /* until the bench check: the BBS stays OFF */

void bbs_start(void);                   /* the GUI, the page opened: the first time, all starts */
int bbs_started(void);                  /* any task */
void bbs_listen(int on);                /* the monitor on (as started) or off */
int bbs_listening(void);
uint32_t bbs_seq(void);                 /* changes with what bbs_snap() gives */
void bbs_snap(struct bbs_snap *out);    /* any task; zeros before the start */
/* a message by number: 0, or -1 if there is none */
int bbs_get(uint16_t number, o705_bbs_msg *out);
/* the GUI: message @number deleted (its file too, in a while) or marked
 * read: 0, or -1 (none, or the card behind: try again) */
int bbs_delete(uint16_t number);
int bbs_mark_read(uint16_t number);

/* the BBS call's SSID (0..15) as kept in the settings (bbs_ssid: 0 the
 * default, BBS_SSID_DEFAULT; n + 1 for n), and the value to keep for @ssid */
int bbs_ssid(const struct settings *s);
uint8_t bbs_ssid_value(int ssid);

void bbs_card_poll(void);               /* the remote task, its turn with the card (main.c) */

/* the mailbox as the library's store (o705_bbs_set_store), for when the
 * BBS is switched on; 0 before the start. Not given to the library yet. */
const o705_bbs_store_ops *bbs_store(void);

#endif
