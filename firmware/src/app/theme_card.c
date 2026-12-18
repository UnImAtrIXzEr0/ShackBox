/* The colour themes on the card and the one in use: see theme_card.h */
#undef LOG_TAG
#define LOG_TAG "theme"
#include "FreeRTOS.h"
#include "task.h"
#include "errors.h"
#include "fat.h"
#include "heap_room.h"
#include "lib.h"
#include "log.h"
#include "remote.h"
#include "sd_paths.h"
#include "theme_card.h"

#define DATE  0x5D91                    /* 2026-12-17: no clock here (as memory.c's) */
#define ROOM  UI_THM_MAX                /* the text's block: whole sectors (fat_load) */
#define BARRIER() __asm__ volatile("" ::: "memory")

_Static_assert(ROOM % 512 == 0, "fat_load reads whole sectors");

enum { JOB_NONE, JOB_LIST, JOB_READ, JOB_SAVE };

static volatile int state = THEME_C_IDLE;
static volatile int asked = JOB_NONE;
static char job_name[THEME_NAME_MAX + 1];
static char *save_text;                 /* JOB_SAVE: the file's text, the heap's */
static int save_len;

static char names[THEME_CARD_NAMES][THEME_NAME_MAX + 1];
static int n_names;

static struct ui_theme staged;          /* read for the GUI task */
static struct ui_thm_result staged_res;
static volatile int staged_ready;

int theme_name_ok(const char *name)
{
    int n = 0;

    for (; name[n]; n++) {
        char c = name[n];

        if (n >= THEME_NAME_MAX ||
            !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return 0;
    }
    return n > 0;
}

/* "NAME.THM" into @out (13 bytes) */
static void file_name(char *out, const char *name)
{
    format(out, 13, "%s.%s", name, SDP_THEME_EXT);
}

/* ------------------------------------------------------------ the GUI task */

static void ask(int what, const char *name)
{
    if (state == THEME_C_BUSY)
        return;
    if (name)
        format(job_name, sizeof job_name, "%s", name);
    asked = what;
    BARRIER();
    state = THEME_C_BUSY;
}

void theme_card_list(void)
{
    ask(JOB_LIST, 0);
}

void theme_card_read(const char *name)
{
    if (theme_name_ok(name))
        ask(JOB_READ, name);
}

void theme_card_save(const char *name, const struct ui_theme *t)
{
    int n;

    if (state == THEME_C_BUSY || !theme_name_ok(name))
        return;
    if (!heap_room(ROOM) || !(save_text = pvPortMalloc(ROOM))) {
        save_text = 0;
        state = THEME_C_NOMEM;
        return;
    }
    n = ui_thm_write(t, name, save_text, ROOM);
    if (n <= 0) {                       /* (UI_THM_MAX always holds one) */
        vPortFree(save_text);
        save_text = 0;
        state = THEME_C_ERROR;
        return;
    }
    save_len = n;
    ask(JOB_SAVE, name);
}

int theme_card_state(void)
{
    int s = state;

    BARRIER();
    return s;
}

int theme_card_count(void)
{
    return state != THEME_C_BUSY ? n_names : 0;     /* (the last list, kept) */
}

const char *theme_card_name(int i)
{
    return state != THEME_C_BUSY && i >= 0 && i < n_names ? names[i] : "";
}

int theme_card_take(void)
{
    int took = 0;

    if (staged_ready) {
        BARRIER();
        ui_theme_use(&staged);
        staged_ready = 0;
        took = 1;
    }
    if (state == THEME_C_READ)
        state = THEME_C_IDLE;
    return took;
}

const struct ui_thm_result *theme_card_result(void)
{
    return &staged_res;
}

/* ------------------------------------------------------------ the remote task */

static void listed(const char *name, uint32_t size, int is_dir, void *ctx)
{
    char base[THEME_NAME_MAX + 1];
    int n = 0;

    (void)ctx;
    if (is_dir || size > UI_THM_MAX || n_names >= THEME_CARD_NAMES)
        return;
    while (name[n] && name[n] != '.' && n < THEME_NAME_MAX) {
        base[n] = name[n];
        n++;
    }
    base[n] = 0;
    if (name[n] != '.' || strcmp(name + n + 1, SDP_THEME_EXT) || !theme_name_ok(base))
        return;
    for (int i = 0; i < n_names; i++)
        if (!strcmp(names[i], base))
            return;                     /* in the new folder and the old */
    memcpy(names[n_names++], base, (size_t)n + 1);
}

static int list(void)
{
    int r;

    n_names = 0;
    if (!ic705_dir && card_open())
        return THEME_C_NOCARD;
    r = sdp_each(SDP_THEMES, listed, 0);
    if (r == E_NOCARD)
        return THEME_C_NOCARD;
    return THEME_C_LISTED;              /* (none: an empty list) */
}

/* NAME.THM into staged (Classic if it is not a theme): a THEME_C_* */
static int read_theme(const char *name)
{
    char f[13];
    uint32_t dir, cluster, size;
    char *text;
    int r;

    staged = ui_themes[UI_THEME_CLASSIC];
    staged_res = (struct ui_thm_result){ 0 };
    if (!ic705_dir && card_open())
        return THEME_C_NOCARD;
    file_name(f, name);
    if ((r = sdp_find(SDP_THEMES, f, &dir, &cluster, &size)))
        return r == E_NOCARD ? THEME_C_NOCARD : r == E_NOFILE ? THEME_C_NOFILE : THEME_C_ERROR;
    if (!size || size > UI_THM_MAX)
        return THEME_C_NOTTHEME;
    if (!heap_room(ROOM) || !(text = pvPortMalloc(ROOM)))
        return THEME_C_NOMEM;
    if ((r = fat_load(cluster, size, (uint8_t *)text, ROOM))) {
        vPortFree(text);
        LOGW("%s: %s", f, error_name(r));
        return THEME_C_ERROR;
    }
    r = ui_thm_parse(text, (int)size, &staged, &staged_res);
    vPortFree(text);
    if (r) {
        LOGW("%s: not a theme; Classic", f);
        return THEME_C_NOTTHEME;
    }
    if (staged_res.bad)
        LOGW("%s: %d bad lines, the first line %d", f, staged_res.bad, staged_res.first_bad);
    if (staged_res.fixed)
        LOGW("%s: too little contrast for the%s%s: Classic's", f,
             staged_res.fixed & UI_FIX_TEXT ? " text" : "", staged_res.fixed & UI_FIX_TX ? " transmit red" : "");
    LOGI("%s: %d roles", f, staged_res.set);
    return THEME_C_READ;
}

static int save(const char *name)
{
    char f[13];
    uint32_t dir;
    int r;

    if (!ic705_dir && card_open())
        return THEME_C_NOCARD;
    file_name(f, name);
    if ((r = sdp_write_dir(SDP_THEMES, DATE, 0, &dir)))
        return r == E_NOCARD ? THEME_C_NOCARD : THEME_C_ERROR;
    /* the new text whole under another name first, so a power cut leaves
     * the old theme or the new one */
    r = fat_done(fat_write(dir, SDP_THEME_TMP, (const uint8_t *)save_text, (uint32_t)save_len, DATE, 0));
    if (!r) {
        r = fat_delete(dir, f);
        if (r == E_NOFILE)
            r = 0;
        r = r ? r : fat_done(fat_rename(dir, SDP_THEME_TMP, f));
    }
    if (r) {
        LOGW("%s: %s", f, error_name(r));
        return THEME_C_ERROR;
    }
    LOGI("%s written", f);
    return THEME_C_SAVED;
}

void theme_card_poll(void)
{
    int s;

    if (state != THEME_C_BUSY)
        return;
    switch (asked) {
    case JOB_LIST:
        s = list();
        break;
    case JOB_READ:
        s = read_theme(job_name);
        if (s == THEME_C_READ) {
            BARRIER();
            staged_ready = 1;
        }
        break;
    case JOB_SAVE:
        s = save(job_name);
        break;
    default:
        s = THEME_C_IDLE;
        break;
    }
    if (save_text) {
        vPortFree(save_text);
        save_text = 0;
    }
    asked = JOB_NONE;
    BARRIER();
    state = s;
}

int theme_card_start(const struct settings *s)
{
    char name[THEME_NAME_MAX + 1];

    if (s->theme < UI_THEMES_BUILT_IN) {
        if (s->theme == UI_THEME_CLASSIC)
            return 0;
        staged = ui_themes[s->theme];
    } else if (s->theme == UI_THEME_CARD) {
        memcpy(name, s->theme_card, THEME_NAME_MAX);
        name[THEME_NAME_MAX] = 0;
        if (!theme_name_ok(name)) {
            LOGW("the card theme's name is not one: Classic");
            return 0;
        }
        if (read_theme(name) != THEME_C_READ) {
            LOGW("%s.%s not used: Classic", name, SDP_THEME_EXT);
            return 0;
        }
    } else {
        return 0;                       /* not a theme: Classic */
    }
    LOGI("theme: %s", s->theme == UI_THEME_CARD ? "the card's" : ui_theme_key(s->theme));
    BARRIER();
    staged_ready = 1;
    return 1;
}
