/* The BBS's message files on the card (bbs_card.c): \IC-705\BBS\, one
 * file a message, in bbs_msg.h's format. Only the task that owns the card
 * (the remote task: bbs_card_poll in bbs.c, from main.c's card_poll)
 * calls these; @ic705 is \IC-705's first cluster (ic705_dir). @buf is a
 * file's room, 4-byte aligned, BBS_FILE_MAX bytes. */
#ifndef BBS_CARD_H
#define BBS_CARD_H

#include <stdint.h>
#include "bbs_msg.h"

#define BBS_SCAN 64                     /* files looked at: the newest (highest numbers) */

/* each message file read, lowest number first, to @put (its number set
 * from the name): the files read, or an E_ code (none: 0, no BBS folder
 * yet is not an error). *@bad counts files skipped (not a message, too
 * big, not read). @tmp is room for one. */
int bbs_card_load(uint32_t ic705, uint8_t *buf, o705_bbs_msg *tmp,
                  void (*put)(const o705_bbs_msg *m, void *ctx), void *ctx, int *bad);
/* @m into its file, the folder made if there is none: 0 or an E_ code */
int bbs_card_write(uint32_t ic705, const o705_bbs_msg *m, uint8_t *buf);
/* message @number's file deleted: 0 (also when there was none) or an E_ code */
int bbs_card_delete(uint32_t ic705, uint16_t number);

#endif
