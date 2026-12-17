/* The card's translation file: see lang_card.h */
#include "FreeRTOS.h"
#include "errors.h"
#include "fat.h"
#include "heap_room.h"
#include "lang.h"
#include "lang_card.h"
#include "lib.h"
#include "log.h"
#include "remote.h"
#include "sd.h"

#undef LOG_TAG
#define LOG_TAG "lang"

#define CHUNK 4                         /* sectors read at a time */

/* the file at @cluster, @size bytes, fed to @l; 0, or -1 with why in @why */
static int feed_file(struct lang_load *l, uint32_t cluster, uint32_t size, uint32_t *lba, int max,
                     uint8_t *buf, char *why, int why_n)
{
    uint32_t spc, s = 0, sectors = (size + 511) / 512;
    int k = fat_map(cluster, size, lba, max, &spc);

    if (k < 0 || (uint64_t)k * spc * 512 < size) {
        format(why, why_n, "not read (%s)", k < 0 ? error_name(k) : "short");
        return -1;
    }
    while (s < sectors) {
        uint32_t in = spc - s % spc, n = in < CHUNK ? in : CHUNK, bytes;
        int r;

        if (n > sectors - s)
            n = sectors - s;
        if ((r = sd_read(lba[s / spc] + s % spc, n, buf))) {
            format(why, why_n, "the card failed (%s)", error_name(r));
            return -1;
        }
        bytes = s * 512 + n * 512 <= size ? n * 512 : size - s * 512;
        lang_feed(l, buf, bytes);
        s += n;
    }
    return 0;
}

int lang_card_load(void)
{
    uint32_t cluster, size, need;
    struct lang_load *l;
    uint32_t *lba;
    uint8_t *buf;
    char why[48];
    int max, r = -1;

    if (!ic705_dir || fat_find_in(ic705_dir, LANG_CARD_NAME, 0, &cluster, &size))
        return 0;                       /* no file: English, nothing to say */
    if (!size || size > LANG_CARD_MAX) {
        LOGW(LANG_CARD_NAME ": %lu bytes (at most %d): not used, English shown", (unsigned long)size,
             LANG_CARD_MAX);
        return 0;
    }
    max = (int)((size + 511) / 512) + 1;        /* clusters, at 512 bytes the least */
    need = sizeof *l + (uint32_t)max * 4 + CHUNK * 512 + 3 * 16;
    if (!heap_room(need)) {
        LOGW(LANG_CARD_NAME ": no room in the heap for %lu bytes: not used, English shown",
             (unsigned long)need);
        return 0;
    }
    l = pvPortMalloc(sizeof *l);
    lba = pvPortMalloc((size_t)max * 4);
    buf = pvPortMalloc(CHUNK * 512);
    why[0] = 0;
    if (l && lba && buf && !lang_begin(l)) {
        if (feed_file(l, cluster, size, lba, max, buf, why, sizeof why))
            LOGW(LANG_CARD_NAME ": %s: not used, English shown", why);
        else if ((r = lang_end(l)) < 0)
            LOGW(LANG_CARD_NAME ": not used, English shown: %s", l->why);
        else if (l->bad)
            LOGW(LANG_CARD_NAME ": %s, %d strings; %d lines skipped (English for them), the first: %s",
                 lang_str(STR_LANG_NAME), r, l->bad, l->why);
        else
            LOGI(LANG_CARD_NAME ": %s, %d strings", lang_str(STR_LANG_NAME), r);
    }
    vPortFree(buf);
    vPortFree(lba);
    vPortFree(l);
    return r > 0;
}
