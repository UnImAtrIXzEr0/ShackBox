/* The screen's words' ids (lang.h): made by tools/lang.py gen from
 * ui/lang/en.txt. Do not edit; change en.txt and run it again. */
#ifndef STR_ID_H
#define STR_ID_H

/* STR_NONE: no string (""), for a table's gaps; not in a language file */
enum str_id {
    STR_NONE,
    STR_LANG_NAME,
    STR_N
};

/* the English, for gcc's format checks (tr() in lang.h); not stored */
#define STR_NONE_EN ""
#define STR_LANG_NAME_EN "English"

/* the keys' names, for the host tests only (not in the firmware) */
#ifdef LANG_KEY_NAMES
static const char *const lang_key_names[STR_N] = {
    "",
    "LANG_NAME",
};
#endif

#endif
