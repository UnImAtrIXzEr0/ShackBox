/* A pack's manifest, PACK.TXT (pack.c, docs/SD_LAYOUT.md): what a folder
 * of icons, a language, fonts or a theme on the card is, read before
 * anything in it is used. Text, one KEY=VALUE a line:
 *
 *     # a comment
 *     NAME=Wires look
 *     VERSION=1.0
 *     AUTHOR=N0CALL
 *     LICENCE=CC-BY-4.0
 *     KIND=icons
 *
 * All five keys once each (LICENSE is LICENCE too); keys in any case,
 * spaces around keys and values dropped; blank and # lines skipped; other
 * keys skipped (later versions add some). Values printable: ASCII or
 * whole UTF-8 characters. Anything else, a line past PACK_LINE, a file
 * past PACK_MAX or a kind not asked for, and the pack is not used: its
 * caller keeps the built-in default (pack_use). No allocation, no float,
 * any bytes in: for the host tests and the radio alike. */
#ifndef PACK_H
#define PACK_H

enum pack_kind { PACK_LANG = 1, PACK_FONTS, PACK_ICONS, PACK_THEMES };

enum {                                  /* pack_parse's answers: 0, or one of these */
    PACK_E_NOFILE = 1,                  /* no PACK.TXT (pack_use with no text) */
    PACK_E_TOOBIG,                      /* past PACK_MAX bytes */
    PACK_E_BINARY,                      /* a control byte or broken UTF-8 */
    PACK_E_LONG,                        /* a line past PACK_LINE */
    PACK_E_SYNTAX,                      /* a line with no '=', or no key */
    PACK_E_VALUE,                       /* a value empty or past its room */
    PACK_E_TWICE,                       /* a key given twice */
    PACK_E_MISSING,                     /* a key not given */
    PACK_E_KIND,                        /* KIND not one of lang, fonts, icons, themes */
    PACK_E_WRONG,                       /* not the kind asked for */
};

#define PACK_MAX  2048                  /* the file's bytes, at most */
#define PACK_LINE 128                   /* a line's, without its end */

struct pack {
    char name[32];
    char version[16];
    char author[32];
    char licence[24];
    enum pack_kind kind;
};

/* @n bytes of @text into *@p: 0, or a PACK_E_ code (*@p then empty).
 * @text needs no NUL. */
int pack_parse(const char *text, int n, struct pack *p);
/* pack_parse, then the kind checked against @want: 0 if the pack may be
 * used, else why not (@text 0: PACK_E_NOFILE): the caller then keeps the
 * built-in default. */
int pack_use(const char *text, int n, enum pack_kind want, struct pack *p);
/* "lang" .. "themes"; "?" for anything else */
const char *pack_kind_name(int kind);
/* a PACK_E_ code in words, for the log; "ok" for 0 */
const char *pack_error(int e);

#endif
