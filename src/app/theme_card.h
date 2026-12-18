/* The colour themes on the card and the one in use (theme_card.c,
 * docs/THEMES.md): \SHACKBOX\THEMES\NAME.THM listed, read and written for
 * SET > Display > Theme and its editor, and the theme the settings name
 * put in use at start.
 *
 * As chirp_file.h: the GUI task asks, the remote task (the card's owner)
 * does the job at its next turn, and the GUI task reads the outcome once
 * theme_card_state() is no longer THEME_C_BUSY. Only the GUI task changes
 * the colours in use (ui_th, theme_set.h): it takes a theme read for it
 * (theme_card_take). RAM: the list of names and one theme (about 330
 * bytes); the file's text from the heap only while it is read or written
 * (UI_THM_MAX). */
#ifndef THEME_CARD_H
#define THEME_CARD_H

#include "settings.h"
#include "theme_set.h"

#define THEME_CARD_NAMES 12             /* card themes listed; more are not */
#define THEME_NAME_MAX   8              /* NAME of NAME.THM */

enum {
    THEME_C_IDLE,                       /* nothing asked, or taken */
    THEME_C_BUSY,                       /* asked; the remote task's turn */
    THEME_C_LISTED,                     /* the list made (theme_card_count) */
    THEME_C_READ,                       /* a theme read: theme_card_take(), theme_card_result() */
    THEME_C_SAVED,                      /* written */
    THEME_C_NOFILE,                     /* no such file */
    THEME_C_NOCARD,                     /* no card */
    THEME_C_NOTTHEME,                   /* empty, binary, too big or no role in it: not used */
    THEME_C_NOMEM,                      /* no heap for the text */
    THEME_C_ERROR,                      /* the card said no */
};

/* @name is a theme's NAME: 1 to 8 of A-Z 0-9 _ - */
int theme_name_ok(const char *name);

/* ---- the GUI task */
void theme_card_list(void);             /* the card's themes listed */
void theme_card_read(const char *name); /* NAME.THM read, for theme_card_take() */
/* @t written as NAME.THM: THEME.TMP first, then renamed; one there before
 * is replaced */
void theme_card_save(const char *name, const struct ui_theme *t);
int theme_card_state(void);
int theme_card_count(void);             /* THEME_C_LISTED: names listed */
const char *theme_card_name(int i);     /* ... the i-th, "" past them */
/* a theme the remote task read (at start, or theme_card_read) into use,
 * the state back to idle: 1 if there was one */
int theme_card_take(void);
/* what the last read found: roles, bad lines, the contrast mended */
const struct ui_thm_result *theme_card_result(void);

/* ---- the remote task */
void theme_card_poll(void);
/* At start, once the settings are read (main.c card_ready): the theme
 * they name staged for the GUI task (a card theme read now; a missing or
 * bad file: Classic, a W line). 1 if it is not Classic: the main screen,
 * built before, wants building again. */
int theme_card_start(const struct settings *s);

#endif
