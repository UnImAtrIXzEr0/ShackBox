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
 * The file's place is here and nowhere else. \IC-705\LANG.TXT for now,
 * one language on the card; to become \SHACKBOX\LANG\<code>.TXT with a
 * choice in SET once the card has a SHACKBOX folder. */
#ifndef APP_LANG_CARD_H
#define APP_LANG_CARD_H

#define LANG_CARD_NAME "LANG.TXT"               /* in \IC-705\ */
#define LANG_CARD_MAX  (256 * 1024)             /* a bigger file is not one of these */

/* the remote task, once the card is open, before ui_cmd_started(): 1 if
 * a translation is now in use (the main screen, built before it, wants
 * building again), 0 if not */
int lang_card_load(void);

#endif
