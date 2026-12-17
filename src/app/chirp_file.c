/* CHIRP.CSV on the card: see chirp_file.h */
#undef LOG_TAG
#define LOG_TAG "chirp"
#include "FreeRTOS.h"
#include "task.h"
#include "chirp_file.h"
#include "errors.h"
#include "fat.h"
#include "heap_room.h"
#include "lib.h"
#include "log.h"
#include "radio.h"
#include "remote.h"
#include "sd_paths.h"
#include "sd.h"

#define DATE  0x5B87                    /* 2025-12-07: no clock yet (as memory.c) */
#define LBA_N 64                        /* clusters mapped: 128 KB at 2 KB a cluster */
#define BARRIER() __asm__ volatile("" ::: "memory")

enum { JOB_NONE, JOB_IMPORT, JOB_EXPORT, JOB_EXPORT_REPLACE };

/* the import's heap block, kept until chirp_file_done() */
struct job {
    struct chirp_import imp;
    struct chirp_rd rd;
    uint32_t lba[LBA_N];
    uint8_t sector[512] __attribute__((aligned(4)));
};

static struct job *job;
static volatile int asked = JOB_NONE;
static volatile int state = CHIRP_F_IDLE;
static volatile int forget;             /* done while busy: the outcome not wanted */
static int exported;

/* ------------------------------------------------------------ the place */

uint32_t chirp_file_dir(void)
{
    uint32_t dir;

    if (!ic705_dir && card_open())
        return 0;
    return ic705_dir && !sdp_file_dir(SDF_CHIRP, &dir) ? dir : 0;
}

const char *chirp_file_path(void)
{
    static char t[40];                  /* (the gui task's) */

    sdp_file_path(SDF_CHIRP, t, sizeof t);
    return t;
}

/* ------------------------------------------------------------ the GUI task */

static void ask(int what)
{
    if (state == CHIRP_F_BUSY)
        return;
    chirp_file_done();
    asked = what;
    BARRIER();
    state = CHIRP_F_BUSY;
}

void chirp_file_import(void)
{
    ask(JOB_IMPORT);
}

void chirp_file_export(int replace)
{
    ask(replace ? JOB_EXPORT_REPLACE : JOB_EXPORT);
}

int chirp_file_state(void)
{
    int s = state;

    BARRIER();
    return s;
}

const struct chirp_import *chirp_file_import_list(void)
{
    return state == CHIRP_F_READ && job ? &job->imp : 0;
}

int chirp_file_exported(void)
{
    return state == CHIRP_F_WROTE ? exported : 0;
}

int chirp_file_apply(void)
{
    int n = 0;

    if (state != CHIRP_F_READ || !job)
        return 0;
    for (int ch = 0; ch < MEM_N; ch++)
        if (job->imp.set[ch]) {
            memory_put(ch, &job->imp.ch[ch]);
            n++;
        }
    LOGI("%s: %d channels imported", CHIRP_FILE, n);
    chirp_file_done();
    return n;
}

void chirp_file_done(void)
{
    if (state == CHIRP_F_BUSY) {
        forget = 1;                     /* the remote task's: it lets it go when done */
        return;
    }
    if (job) {
        vPortFree(job);
        job = 0;
    }
    state = CHIRP_F_IDLE;
}

void chirp_file_ranges(char *out, int size, const struct chirp_import *imp)
{
    int n = 0;

    out[0] = 0;
    for (int ch = 0; ch < MEM_N; ch++) {
        int end = ch, k;
        char t[16];

        if (!imp->set[ch])
            continue;
        while (end + 1 < MEM_N && imp->set[end + 1])
            end++;
        k = end > ch ? format(t, sizeof t, "%s%d-%d", n ? ", " : "", ch + 1, end + 1)
                     : format(t, sizeof t, "%s%d", n ? ", " : "", ch + 1);
        if (n + k + 5 > size) {         /* room for ", ..." and the 0 */
            if (n + 5 <= size)
                format(out + n, size - n, "%s...", n ? ", " : "");
            return;
        }
        memcpy(out + n, t, (unsigned)k + 1);
        n += k;
        ch = end;
    }
}

/* ------------------------------------------------------------ staging */

void chirp_file_stage(void *ctx, const struct chirp_row *r)
{
    struct chirp_import *imp = ctx;
    int why = r->why;

    imp->rows++;
    if (!why && imp->set[r->ch])
        why = CHIRP_W_REPEAT;           /* the first row for a channel counts */
    if (why) {
        imp->skipped++;
        if (imp->n_first < CHIRP_FIRST) {
            struct chirp_skip *s = &imp->first[imp->n_first++];

            s->line = r->line;
            s->why = why;
            if (why == CHIRP_W_REPEAT)
                format(s->what, sizeof s->what, "%d", r->ch + 1);
            else
                memcpy(s->what, r->what, sizeof s->what);
        }
        return;
    }
    imp->set[r->ch] = 1;
    imp->ch[r->ch] = r->c;
    imp->taken++;
    for (int i = 0; i < CHIRP_DROPS; i++)
        if (r->drops & (1u << i))
            imp->drops[i]++;
}

/* ------------------------------------------------------------ the remote task */

static int import(void)
{
    uint32_t dir, cluster, size, spc;
    int k, r;

    if (!(dir = chirp_file_dir()))
        return CHIRP_F_NOCARD;
    if (fat_find_in(dir, CHIRP_FILE, 0, &cluster, &size))
        return CHIRP_F_NOFILE;
    if (!size)
        return CHIRP_F_EMPTY;
    if (size > CHIRP_FILE_MAX)
        return CHIRP_F_BIG;
    if (!heap_room(sizeof *job) || !(job = pvPortMalloc(sizeof *job)))
        return CHIRP_F_NOMEM;
    memset(job, 0, sizeof *job);
    if ((k = fat_map(cluster, size, job->lba, LBA_N, &spc)) < 0) {
        LOGW("%s: %s", CHIRP_FILE, error_name(k));
        return k == E_TOOBIG ? CHIRP_F_BIG : CHIRP_F_ERROR;
    }
    chirp_rd_init(&job->rd, radio_can_tune, chirp_file_stage, &job->imp);
    for (uint32_t o = 0; o < size; o += 512) {
        uint32_t n = size - o < 512 ? size - o : 512;

        if ((r = sd_read(job->lba[o / (512 * spc)] + o / 512 % spc, 1, job->sector))) {
            LOGW("%s: %s", CHIRP_FILE, error_name(r));
            return CHIRP_F_ERROR;
        }
        chirp_rd_feed(&job->rd, (const char *)job->sector, (int)n);
    }
    r = chirp_rd_end(&job->rd);
    LOGI("%s: %d rows, %d channels staged, %d skipped", CHIRP_FILE, job->imp.rows,
         job->imp.taken, job->imp.skipped);
    return r == CHIRP_R_OK ? CHIRP_F_READ : r == CHIRP_R_EMPTY ? CHIRP_F_EMPTY : CHIRP_F_NOTCHIRP;
}

static int export(int replace)
{
    uint32_t dir, cluster, size, room = (CHIRP_ROW_MAX * (MEM_N + 1) + 3) & ~3u;
    char *text;
    int n, k, r;

    exported = 0;
    if (!(dir = chirp_file_dir()))
        return CHIRP_F_NOCARD;
    if (!replace && !fat_find_in(dir, CHIRP_FILE, 0, &cluster, &size))
        return CHIRP_F_EXISTS;
    if (!heap_room(room) || !(text = pvPortMalloc(room)))
        return CHIRP_F_NOMEM;
    n = chirp_format_header(text, (int)room);
    for (int ch = 0; ch < MEM_N && n >= 0; ch++) {
        struct mem_ch c;

        if (!memory_get(ch, &c))
            continue;
        k = chirp_format_row(text + n, (int)room - n, ch, &c);
        n = k < 0 ? -1 : n + k;
        exported += k >= 0;
    }
    r = n < 0 ? E_TOOBIG : fat_done(fat_write(dir, CHIRP_FILE, (const uint8_t *)text, (uint32_t)n, DATE, 0));
    vPortFree(text);
    if (r) {
        LOGW("%s: %s", CHIRP_FILE, error_name(r));
        return CHIRP_F_ERROR;
    }
    LOGI("%s: %d channels written", CHIRP_FILE, exported);
    return CHIRP_F_WROTE;
}

void chirp_file_poll(void)
{
    int s, what;

    if (state != CHIRP_F_BUSY)
        return;
    what = asked;
    if (what == JOB_IMPORT) {
        s = import();
        if (s != CHIRP_F_READ && job) {
            vPortFree(job);
            job = 0;
        }
    } else {
        s = export(what == JOB_EXPORT_REPLACE);
    }
    asked = JOB_NONE;
    if (forget && job) {
        vPortFree(job);
        job = 0;
    }
    if (forget)
        s = CHIRP_F_IDLE;
    forget = 0;
    BARRIER();
    state = s;
}
