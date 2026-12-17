/* The BBS's message files on the card: see bbs_card.h */
#include "bbs_card.h"
#include "errors.h"
#include "lib.h"
#include "fat.h"

#define DATE 0x5B87                     /* 2025-12-07: no clock (as memory.c, mpad.c) */

struct scan {
    uint16_t num[BBS_SCAN];             /* the highest numbers seen */
    int n;
};

/* fat_dir's: a message file's number kept, the highest BBS_SCAN of them */
static void each(const char *name, uint32_t size, int is_dir, void *ctx)
{
    struct scan *s = ctx;
    int v = is_dir ? -1 : bbs_msg_number(name), low = 0;

    if (v < 0)
        return;
    if (s->n < BBS_SCAN) {
        s->num[s->n++] = (uint16_t)v;
        return;
    }
    for (int i = 1; i < s->n; i++)
        if (s->num[i] < s->num[low])
            low = i;
    if (s->num[low] < v)
        s->num[low] = (uint16_t)v;
}

int bbs_card_load(uint32_t ic705, uint8_t *buf, o705_bbs_msg *tmp,
                  void (*put)(const o705_bbs_msg *m, void *ctx), void *ctx, int *bad)
{
    struct scan s;
    uint32_t dir, cluster, size;
    int r, read = 0, skipped = 0;

    if (bad)
        *bad = 0;
    if (!ic705)
        return E_NOCARD;
    if (fat_find_in(ic705, BBS_DIR, 1, &dir, &size))
        return 0;                       /* no folder yet: no mail */
    s.n = 0;
    if ((r = fat_dir(dir, each, &s)))
        return r;
    for (int i = 1; i < s.n; i++)       /* lowest first */
        for (int j = i; j > 0 && s.num[j - 1] > s.num[j]; j--) {
            uint16_t t = s.num[j];

            s.num[j] = s.num[j - 1];
            s.num[j - 1] = t;
        }
    for (int i = 0; i < s.n; i++) {
        char name[BBS_NAME_LEN];

        bbs_msg_name(s.num[i], name);
        if (fat_find_in(dir, name, 0, &cluster, &size) || !size || size > BBS_FILE_MAX ||
            fat_load(cluster, size, buf, BBS_FILE_MAX) ||
            bbs_msg_parse((const char *)buf, (int)size, tmp)) {
            skipped++;
            continue;
        }
        tmp->number = s.num[i];
        put(tmp, ctx);
        read++;
    }
    if (bad)
        *bad = skipped;
    return read;
}

int bbs_card_write(uint32_t ic705, const o705_bbs_msg *m, uint8_t *buf)
{
    char name[BBS_NAME_LEN];
    uint32_t dir;
    int n, r;

    if (!ic705)
        return E_NOCARD;
    if (bbs_msg_name(m->number, name))
        return E_UNUSABLE;
    n = bbs_msg_format((char *)buf, BBS_FILE_MAX, m);
    if (n < 0)
        return E_TOOBIG;
    if ((r = fat_mkdir(ic705, BBS_DIR, DATE, 0, &dir)))
        return r;
    return fat_done(fat_write(dir, name, buf, (uint32_t)n, DATE, 0));
}

int bbs_card_delete(uint32_t ic705, uint16_t number)
{
    char name[BBS_NAME_LEN];
    uint32_t dir, size;
    int r;

    if (!ic705)
        return E_NOCARD;
    if (bbs_msg_name(number, name) || fat_find_in(ic705, BBS_DIR, 1, &dir, &size))
        return 0;                       /* no folder: no file */
    r = fat_done(fat_delete(dir, name));
    return r == E_NOFILE ? 0 : r;
}
