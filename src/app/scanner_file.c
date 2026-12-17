/* The scanner's card side: see scanner_file.h. Receive only. */
#undef LOG_TAG
#define LOG_TAG "scanner"
#include "FreeRTOS.h"
#include "task.h"
#include "errors.h"
#include "fat.h"
#include "lib.h"
#include "log.h"
#include "page_mem.h"
#include "radio.h"
#include "remote.h"
#include "sd_paths.h"
#include "scanner_file.h"
#include "scanner_log.h"
#include "sd.h"

#define DATE 0x5B87                     /* 2025-12-07: no clock for the card yet (as memory.c) */
#define BARRIER() __asm__ volatile("" ::: "memory")

static struct scanner_mem *volatile blk;
static volatile int state = SCNR_F_IDLE;

/* ------------------------------------------------------------ the GUI task */

struct scanner_mem *scanner_file_open(int *wait)
{
    struct scanner_mem *m;

    *wait = state != SCNR_F_IDLE;
    if (*wait)
        return 0;
    if (!(m = page_mem_take(sizeof *m, "scanner")))
        return 0;
    memset(m, 0, sizeof *m);
    blk = m;
    BARRIER();
    state = SCNR_F_LOADING;
    return m;
}

int scanner_file_state(void)
{
    int s = state;

    BARRIER();
    return s;
}

void scanner_file_line(struct scanner_mem *m, const char *t, int n)
{
    uint32_t head = m->head, used = head - m->tail;

    if (n <= 0)
        return;
    if (used + (uint32_t)n > SCNR_RING) {
        m->lost_ring++;
        return;
    }
    for (int i = 0; i < n; i++)
        m->ring[(head + (uint32_t)i) % SCNR_RING] = t[i];
    BARRIER();
    m->head = head + (uint32_t)n;
}

void scanner_file_close(struct scanner_mem *m)
{
    if (!m || m != blk)
        return;
    BARRIER();
    taskENTER_CRITICAL();
    state = SCNR_F_CLOSING;
    taskEXIT_CRITICAL();
}

const char *scanner_file_path(void)
{
    static char t[40];                  /* (the gui task's) */

    sdp_file_path(SDF_SCANNER, t, sizeof t);
    return t;
}

/* ------------------------------------------------------------ the remote task */

/* the folder of file @f (sd_paths.h), 0 if no card */
static uint32_t dir_now(int f)
{
    uint32_t dir;

    if (!ic705_dir && card_open())
        return 0;
    return ic705_dir && !sdp_file_dir(f, &dir) ? dir : 0;
}

static int load(struct scanner_mem *m)
{
    uint32_t dir, cluster, size, spc;
    int k, r;

    if (!(dir = dir_now(SDF_SCANNER)))
        return SCNR_R_NOCARD;
    if (fat_find_in(dir, SCAN_FILE, 0, &cluster, &size))
        return SCNR_R_NOFILE;
    if (size > SCNR_FILE_MAX)
        return SCNR_R_BIG;
    scanner_rd_init(&m->rd, &m->list, radio_can_tune);
    if (!size)
        return SCNR_R_FILE;
    if ((k = fat_map(cluster, size, m->lba, SCNR_LBA, &spc)) < 0) {
        LOGW("%s: %s", SCAN_FILE, error_name(k));
        return k == E_TOOBIG ? SCNR_R_BIG : SCNR_R_ERROR;
    }
    for (uint32_t o = 0; o < size; o += 512) {
        uint32_t n = size - o < 512 ? size - o : 512;

        if ((r = sd_read(m->lba[o / (512 * spc)] + o / 512 % spc, 1, m->sector))) {
            LOGW("%s: %s", SCAN_FILE, error_name(r));
            scanner_list_clear(&m->list);
            return SCNR_R_ERROR;
        }
        scanner_rd_feed(&m->rd, (const char *)m->sector, (int)n);
    }
    scanner_rd_end(&m->rd);
    LOGI("%s: %d channels, %d groups, %d lines skipped", SCAN_FILE, m->list.n, m->list.n_groups,
         m->list.bad);
    return SCNR_R_FILE;
}

/* the ring's lines to the card: all, or (@all 0) once due */
static void flush(struct scanner_mem *m, uint32_t now, int all)
{
    uint32_t tail = m->tail, head = m->head, used = head - tail, dir;
    int r = 0, lines = 0;

    BARRIER();
    if (!used || (!all && used < SCNR_RING / 2 && now - m->last_ms < SCNR_FLUSH_MS))
        return;
    for (uint32_t i = tail; i != head; i++)
        lines += m->ring[i % SCNR_RING] == '\n';
    if (!(dir = dir_now(SDF_SCANLOG))) {
        r = E_NOCARD;
    } else {
        uint32_t at = tail % SCNR_RING, first = SCNR_RING - at < used ? SCNR_RING - at : used;

        /* the ring's end first, then its start (lines may straddle it:
         * the two appends join them up) */
        r = scanner_log_write(dir, m->ring + at, first, SCNR_LOG_MAX, DATE, 0);
        if (!r && used > first)
            r = fat_append(dir, SCAN_LOG, (const uint8_t *)m->ring, used - first, DATE, 0);
    }
    if (r) {
        LOGW("%s: %s", SCAN_LOG, error_name(r));
        m->lost_card += (uint32_t)lines;
    } else {
        m->written += (uint32_t)lines;
    }
    m->last_ms = now;
    BARRIER();
    m->tail = head;
}

void scanner_file_poll(uint32_t now_ms)
{
    struct scanner_mem *m = blk;
    int s = state;

    BARRIER();
    if (!m)
        return;
    if (s == SCNR_F_LOADING) {
        m->result = load(m);
        m->last_ms = now_ms;
        BARRIER();
        taskENTER_CRITICAL();           /* closed meanwhile: CLOSING stands */
        if (state == SCNR_F_LOADING)
            state = SCNR_F_LOADED;
        taskEXIT_CRITICAL();
    } else if (s == SCNR_F_LOADED) {
        flush(m, now_ms, 0);
    } else if (s == SCNR_F_CLOSING) {
        flush(m, now_ms, 1);
        if (m->lost_ring || m->lost_card)
            LOGW("%s: %u lines written, %u lost", SCAN_LOG, (unsigned)m->written,
                 (unsigned)(m->lost_ring + m->lost_card));
        blk = 0;
        vPortFree(m);
        BARRIER();
        state = SCNR_F_IDLE;
    }
}
