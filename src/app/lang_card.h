/* The screen's words in another language (docs/LANGUAGES.md): the card's
 * translation file, read once at start into ui/lang.c's table. No file:
 * English, nothing said. A file it cannot use: English, and one W line in
 * the log saying why; bad lines in a file it uses: English for those keys,
 * the count and the first in one W line. A file used: an I line.
 *
 * Memory: none without a file. With one, it is read twice: counted, then
 * into heap memory of just the size it needs (LANG_MEM, at most 40 KB of
 * text and 2 bytes a string), kept for good; no room for that, English
 * and a W line. About 3 KB more is borrowed while it reads, and given
 * back.
 *
 * Its letters: a translation with characters the built-in fonts lack
 * (lang.h lang_builtin) is used only with its font, \IC-705\LANG.FNT
 * (LANG_FONT_NAME, ui/lang_font.h), read between the counting and the
 * reading into heap memory, a block a size, and made the built-in fonts'
 * fallback, kept for good. No font, or one that is bad, too big or finds
 * no room: English, nothing kept, one W line. A plain translation reads
 * no font.
 *
 * The file's place: \IC-705\LANG.TXT for now, its name LANG_CARD_NAME in
 * fs/sd_paths.h with the card's other names; one language on the card.
 * To become \SHACKBOX\LANG\<code>.TXT with a choice in SET. */
#ifndef APP_LANG_CARD_H
#define APP_LANG_CARD_H

#include "sd_paths.h"                           /* LANG_CARD_NAME, in \IC-705 */

#define LANG_CARD_MAX  (256 * 1024)             /* a bigger file is not one of these */

/* the remote task, once the card is open, before ui_cmd_started(): 1 if
 * a translation is now in use (the main screen, built before it, wants
 * building again), 0 if not */
int lang_card_load(void);

#endif
