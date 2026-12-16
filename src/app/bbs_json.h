/* The BBS's web page data (bbs_json.c), pure C for the host tests: the
 * copy (struct bbs_snap) and a message as JSON, for web.c's /bbs.json
 * and /bbs/msg. Strings are escaped ("\"", "\\", control bytes and bytes
 * past 0x7E as \u00XX, CR LF TAB as \r \n \t). A buffer too small gives
 * -1 and an empty string, never half an object; BBS_JSON_MAX holds the
 * biggest copy there can be (the host test fills one to the brim). */
#ifndef BBS_JSON_H
#define BBS_JSON_H

#include "bbs_mon.h"

#define BBS_JSON_MAX 10240

/* the copy as JSON:
 *   {"started":1,"tx":"locked","call":"N0CALL-1","call_state":0,
 *    "listening":1,"hz":146520000,"allowed":1,"band":"allowed for ...",
 *    "frames":12,"requests":1,
 *    "heard":[{"age":5,"utc":"12:34","to_us":0,"line":"W1AW>APRS:..."}],
 *    "tries":[{"from":"W1AW-7","count":3,"age":10,"utc":"12:34","answer":1}],
 *    "card":"ok","card_err":0,"bad_files":0,"dropped":0,
 *    "mail":[{"n":12,"read":0,"from":"W1AW","to":"N0CALL","subject":"..."}]}
 * lists newest first; age in seconds; utc "" when it was not known;
 * card "reading", "ok", "none" (RAM only) or "error". Its length, or -1. */
int bbs_json_snap(const struct bbs_snap *s, char *out, int size);
/* {"n":12,"read":0,"from":"W1AW","to":"N0CALL","subject":"...","body":"..."},
 * the body's lines ending in \r; its length, or -1 */
int bbs_json_msg(const o705_bbs_msg *m, char *out, int size);
/* {"started":0}: the BBS page not opened yet on the radio */
int bbs_json_off(char *out, int size);

/* the writer: everything appended or nothing (over set), then _end */
struct bbs_jw {
    char *out;
    int size, n, over;
};
void bbs_jw_init(struct bbs_jw *w, char *out, int size);
void bbs_jw_raw(struct bbs_jw *w, const char *s);
void bbs_jw_str(struct bbs_jw *w, const char *s, int max);     /* quoted; max < 0: to the NUL */
void bbs_jw_num(struct bbs_jw *w, long v);
int bbs_jw_end(struct bbs_jw *w);       /* the length, or -1 and out "" */

#endif
