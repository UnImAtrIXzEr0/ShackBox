/* Voice memories on the card, the remote task's side: see vmem.h. The
 * files are VMEM1.SBV .. VMEM8.SBV where recordings go (SDP_RECORD); a
 * clip is read or written whole, once. */
#include "errors.h"
#include "lib.h"
#include "fat.h"
#include "gps.h"
#include "log.h"
#include "recfile.h"
#include "remote.h"
#include "sd_paths.h"
#include "vmem.h"

#undef LOG_TAG
#define LOG_TAG "vmem"

#define DATE 0x5B87                     /* 2025-12-07: a file's date without the GPS's (as rec.c) */

/* the GPS's date and time if it has them, else DATE */
static void stamp(uint16_t *date, uint16_t *time)
{
    if (gps.time_ok && gps.year >= 2020 && gps.year < 2100) {
        *date = rec_fat_date(gps.year, gps.month, gps.day);
        *time = rec_fat_time(gps.hh, gps.mm, gps.ss);
    } else {
        *date = DATE;
        *time = 0;
    }
}

/* each slot's header (the first sector of its file) */
static int scan(struct vmem_mem *m)
{
    uint32_t dir, cluster, size;

    if (!ic705_dir)
        return E_NOCARD;
    for (int i = 0; i < SBX_VM_SLOTS; i++) {
        m->have[i] = 0;
        if (!m->names[i][0] || sdp_find(SDP_RECORD, m->names[i], &dir, &cluster, &size) ||
            size < SBX_VM_HEADER)
            continue;
        /* the first sector only, into the clip's room (unused meanwhile) */
        if (fat_load(cluster, 512, m->clip, VMEM_CLIP))
            continue;
        memcpy(m->hdr[i], m->clip, SBX_VM_HEADER);
        m->have[i] = 1;
    }
    return 0;
}

static int save(struct vmem_mem *m, int s)
{
    uint32_t dir;
    uint16_t date, time;
    int r;

    if (!ic705_dir)
        return E_NOCARD;
    stamp(&date, &time);
    if ((r = sdp_write_dir(SDP_RECORD, date, time, &dir)))
        return r;
    if ((r = fat_done(fat_write(dir, m->names[s], m->clip, m->clip_n, date, time))))
        return r;
    memcpy(m->hdr[s], m->clip, SBX_VM_HEADER);
    m->have[s] = 1;
    return 0;
}

static int load(struct vmem_mem *m, int s)
{
    uint32_t dir, cluster, size;
    int r;

    if (!ic705_dir)
        return E_NOCARD;
    if ((r = sdp_find(SDP_RECORD, m->names[s], &dir, &cluster, &size)))
        return r;
    if (size < SBX_VM_HEADER)
        return E_EMPTY;
    if (size > VMEM_CLIP)
        return E_TOOBIG;
    if ((r = fat_load(cluster, size, m->clip, VMEM_CLIP)))
        return r;
    m->clip_n = size;
    return 0;
}

static int delete_one(struct vmem_mem *m, int s)
{
    uint32_t dir, cluster, size;
    int r;

    if (!ic705_dir)
        return E_NOCARD;
    if ((r = sdp_find(SDP_RECORD, m->names[s], &dir, &cluster, &size)))
        return r;
    if ((r = fat_done(fat_delete(dir, m->names[s]))))
        return r;
    m->have[s] = 0;
    return 0;
}

void vmem_card_poll(void)
{
    struct vmem_mem *m = vmem_m;
    int job = vmem_card_job, s = vmem_card_slot, r;

    if (!m || job == CJ_NONE || job == CJ_DONE || s < 0 || s >= SBX_VM_SLOTS)
        return;
    r = job == CJ_SCAN ? scan(m) : job == CJ_SAVE ? save(m, s) : job == CJ_LOAD ? load(m, s) : delete_one(m, s);
    if (r && job != CJ_SCAN)
        LOGW("%s: %s", m->names[s], error_name(r));
    vmem_card_result = r;
    vmem_card_job = CJ_DONE;
}
