/* Where each kind of file lives on the card: see sd_paths.h */
#undef LOG_TAG                          /* (a host test may include this with a module) */
#define LOG_TAG "card"
#include "errors.h"
#include "fat.h"
#include "lib.h"
#include "log.h"
#include "remote.h"
#include "sd_paths.h"

#define MADE_ON 0x5D90                  /* 2026-12-16: the folders are made before any clock */

static const struct {
    const char *name;                   /* in \SHACKBOX */
    const char *old;                    /* in \IC-705; "": \IC-705 itself */
} kinds[SDP_KINDS] = {
    [SDP_MAPS]    = { SDP_D_MAPS,    "" },
    [SDP_SPLASH]  = { SDP_D_SPLASH,  "" },
    [SDP_SSTV]    = { SDP_D_SSTV,    SSTV_DIR },
    [SDP_RECORD]  = { SDP_D_RECORD,  REC_DIR },
    [SDP_PICTURE] = { SDP_D_PICTURE, PIC_DIR },
    [SDP_NAVTEX]  = { SDP_D_NAVTEX,  NAVTEX_DIR },
    [SDP_BBS]     = { SDP_D_BBS,     BBS_DIR },
    [SDP_ACARS]   = { SDP_D_ACARS,   ACARS_DIR },
    [SDP_LOGS]    = { SDP_D_LOGS,    LOGS_DIR },
};

static uint32_t ready;                  /* bit k: kind k's new folder, after sdp_start */

static int bad_kind(int k)
{
    return k < 0 || k >= SDP_KINDS;
}

int sdp_start(void)
{
    uint32_t home, dir;
    int r;

    ready = 0;
    if (!ic705_dir)
        return E_NOCARD;                /* no card, or not ours: said already (card_open) */
    if ((r = fat_mkdir(0, SDP_NEW_HOME, MADE_ON, 0, &home))) {
        LOGW("%s not made: %s; files stay in %s", SDP_NEW_PATH, error_name(r), SDP_OLD_PATH);
        return r;
    }
    for (int k = 0; k < SDP_KINDS; k++) {
        /* the first failure ends it: a card that fails once may fail each
         * time, after its time-out, and the start would wait for each */
        if ((r = fat_mkdir(home, kinds[k].name, MADE_ON, 0, &dir))) {
            LOGW("%s\\%s not made: %s; it and the folders after it stay in %s", SDP_NEW_PATH,
                 kinds[k].name, error_name(r), SDP_OLD_PATH);
            return r;
        }
        ready |= 1u << k;
    }
    return 0;
}

int sdp_ready(int k)
{
    return !bad_kind(k) && (ready >> k & 1);
}

int sdp_new_dir(int k, uint32_t *dir)
{
    uint32_t home, size;
    int r;

    if (bad_kind(k))
        return E_UNUSABLE;
    if (!ic705_dir)
        return E_NOCARD;
    if ((r = fat_find_in(0, SDP_NEW_HOME, 1, &home, &size)))
        return r;
    return fat_find_in(home, kinds[k].name, 1, dir, &size);
}

int sdp_old_dir(int k, uint32_t *dir)
{
    uint32_t size;

    if (bad_kind(k))
        return E_UNUSABLE;
    if (!ic705_dir)
        return E_NOCARD;
    if (!kinds[k].old[0]) {
        *dir = ic705_dir;
        return 0;
    }
    return fat_find_in(ic705_dir, kinds[k].old, 1, dir, &size);
}

int sdp_write_dir(int k, uint16_t date, uint16_t time, uint32_t *dir)
{
    int r = sdp_new_dir(k, dir);

    if (r != E_NOFILE)
        return r;                       /* there (0), or no card, or the card failed */
    if (!kinds[k].old[0]) {
        *dir = ic705_dir;
        return 0;
    }
    return fat_mkdir(ic705_dir, kinds[k].old, date, time, dir);    /* as before there was \SHACKBOX */
}

int sdp_find(int k, const char *name, uint32_t *dir, uint32_t *cluster, uint32_t *size)
{
    uint32_t d;
    int r;

    if (!sdp_new_dir(k, &d) && !fat_find_in(d, name, 0, cluster, size)) {
        *dir = d;
        return 0;
    }
    if ((r = sdp_old_dir(k, &d)))
        return r;
    if ((r = fat_find_in(d, name, 0, cluster, size)))
        return r;
    *dir = d;
    return 0;
}

int sdp_each(int k, void (*fn)(const char *name, uint32_t size, int is_dir, void *ctx), void *ctx)
{
    uint32_t d;
    int r, listed = 0, first = 0;

    if (bad_kind(k))
        return E_UNUSABLE;
    if (!ic705_dir)
        return E_NOCARD;
    for (int at = 0; at < 2; at++) {
        r = at ? sdp_old_dir(k, &d) : sdp_new_dir(k, &d);
        if (r == E_NOFILE)
            continue;
        if (!r && !(r = fat_dir(d, fn, ctx)))
            listed++;
        else if (!first)
            first = r;
    }
    return listed ? 0 : first ? first : E_NOFILE;
}

int sdp_path(int k, int at, char *out, int size)
{
    if (bad_kind(k))
        return format(out, size, "?");
    if (at == SDP_AT_WRITE)
        at = sdp_ready(k) ? SDP_AT_NEW : SDP_AT_OLD;
    if (at == SDP_AT_NEW)
        return format(out, size, "%s\\%s", SDP_NEW_PATH, kinds[k].name);
    if (kinds[k].old[0])
        return format(out, size, "%s\\%s", SDP_OLD_PATH, kinds[k].old);
    return format(out, size, "%s", SDP_OLD_PATH);
}

#undef LOG_TAG
