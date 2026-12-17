/* MENU > DIGITAL > POTA and the card: see pota_card.h */
#define LOG_TAG "pota"
#include "FreeRTOS.h"
#include "task.h"
#include "errors.h"
#include "fat.h"
#include "heap_room.h"
#include "lib.h"
#include "log.h"
#include "page_mem.h"
#include "pota_card.h"
#include "remote.h"
#include "sd_paths.h"

#define RETRY pdMS_TO_TICKS(10000)      /* a card that failed: tried again after this */

/* The page's contacts and spot list: from the heap while the page is
 * open (pota_card_open), gone when it closes. The pointer and what it
 * points to change under the critical section only; the long reads (the
 * count, the dupe check) hold the other tasks instead (no interrupt
 * touches them). */
struct pota_mem {
    struct pota_log list;               /* the contacts kept: the day's, and new ones */
    struct pota_spots spots;
};
static struct pota_mem *mem;

/* under the critical section, the page open or not */
static struct {
    struct pota_qso q;
    char my_call[POTA_CALL_MAX + 1];
} pend[POTA_CARD_PEND];                 /* to write, oldest first */
static int pend_n;
static struct pota_selfspot qpend[2];
static int qpend_n;
static uint32_t want_date;              /* 0: no load asked */
static int want_spots;                  /* POTA_PROG_*: a list asked */
static int loading;                     /* the list being read again: new contacts go to pend only */
static int spots_state;
static uint32_t seq = 1;
static char note_text[64];

/* the remote task's own */
static uint32_t dir, dir_of;            /* where new files go (SDP_POTA), for this ic705_dir */
static TickType_t failed_at;
static int failed;
/* the references of a day's activation files: index k is A<date><'A'+k> */
static uint32_t refs_date;
static char refs[26][POTA_REF_MAX + 1];
static int refs_n;

static void changed(void)               /* inside the critical section */
{
    seq++;
}

static void note(const char *fmt, const char *a, const char *b)
{
    char t[sizeof note_text];

    format(t, sizeof t, fmt, a, b);
    taskENTER_CRITICAL();
    memcpy(note_text, t, sizeof t);
    changed();
    taskEXIT_CRITICAL();
}

/* ---------------------------------------------------------- GUI side */

int pota_card_open(void)
{
    struct pota_mem *m;

    if (mem)
        return 0;
    if (!(m = page_mem_take(sizeof *m, "POTA page")))
        return -1;
    memset(m, 0, sizeof *m);
    taskENTER_CRITICAL();
    mem = m;
    spots_state = POTA_SPOTS_NONE;
    changed();
    taskEXIT_CRITICAL();
    return 0;
}

void pota_card_close(void)
{
    struct pota_mem *m;

    taskENTER_CRITICAL();
    m = mem;
    mem = 0;
    want_date = 0;                      /* nothing to read into now */
    want_spots = 0;
    changed();
    taskEXIT_CRITICAL();
    vPortFree(m);                       /* the contacts not yet written stay in pend */
}

int pota_card_is_open(void)
{
    return mem != 0;
}

void pota_card_load(uint32_t date)
{
    taskENTER_CRITICAL();
    want_date = date;
    taskEXIT_CRITICAL();
}

int pota_card_log(const struct pota_qso *q, const char *my_call)
{
    int r = -1, k;

    if (pota_qso_ok(q))
        return -2;
    taskENTER_CRITICAL();
    if (mem && pend_n < POTA_CARD_PEND && mem->list.n < POTA_LOG_N) {
        if (!loading)                   /* else the end of the reading adds it */
            pota_log_add(&mem->list, q);
        pend[pend_n].q = *q;
        for (k = 0; my_call && my_call[k] && k < POTA_CALL_MAX; k++)
            pend[pend_n].my_call[k] = my_call[k];
        pend[pend_n].my_call[k] = 0;
        pend_n++;
        changed();
        r = 0;
    }
    taskEXIT_CRITICAL();
    return r;
}

int pota_card_count(int prog, const char *ref, uint32_t date)
{
    int n = 0;

    vTaskSuspendAll();                  /* long: tasks held, interrupts left on */
    if (mem)
        n = pota_count(&mem->list, prog, ref, date);
    xTaskResumeAll();
    return n;
}

int pota_card_dupe(int prog, const struct pota_qso *q)
{
    int d = 0;

    vTaskSuspendAll();
    if (mem)
        d = pota_is_dupe(&mem->list, prog, q);
    xTaskResumeAll();
    return d;
}

int pota_card_recent(int i, struct pota_qso *q)
{
    int ok;

    taskENTER_CRITICAL();
    ok = mem && i >= 0 && i < mem->list.n;
    if (ok)
        *q = mem->list.q[mem->list.n - 1 - i];
    taskEXIT_CRITICAL();
    return ok;
}

int pota_card_queue(const struct pota_selfspot *s)
{
    char line[96];
    int r = -1;

    if (pota_queue_line(line, sizeof line, s) < 0)
        return -1;
    taskENTER_CRITICAL();
    if (qpend_n < (int)(sizeof qpend / sizeof qpend[0])) {
        qpend[qpend_n++] = *s;
        changed();
        r = 0;
    }
    taskEXIT_CRITICAL();
    return r;
}

void pota_card_spots_ask(int prog)
{
    taskENTER_CRITICAL();
    if (mem) {
        want_spots = prog;
        spots_state = POTA_SPOTS_READING;
        changed();
    }
    taskEXIT_CRITICAL();
}

int pota_card_spots(int *n, int *bad)
{
    int st;

    taskENTER_CRITICAL();
    *n = mem ? mem->spots.n : 0;
    *bad = mem ? mem->spots.bad : 0;
    st = mem ? spots_state : POTA_SPOTS_NONE;
    taskEXIT_CRITICAL();
    return st;
}

int pota_card_spot(int i, struct pota_spot *out)
{
    int ok;

    taskENTER_CRITICAL();
    ok = mem && i >= 0 && i < mem->spots.n;
    if (ok)
        *out = mem->spots.s[i];
    taskEXIT_CRITICAL();
    return ok;
}

uint32_t pota_card_seq(void)
{
    return seq;
}

void pota_card_note(char *out, int size)
{
    taskENTER_CRITICAL();
    format(out, size, "%s", note_text);
    taskEXIT_CRITICAL();
}

/* ---------------------------------------------------------- the card */

static uint16_t fat_date(uint32_t d)
{
    return (uint16_t)((d / 10000 - 1980) << 9 | (d / 100 % 100) << 5 | d % 100);
}

static uint16_t fat_time(uint32_t t)
{
    return (uint16_t)((t / 10000) << 11 | (t / 100 % 100) << 5 | t % 100 / 2);
}

/* the folder new files go to (SDP_POTA: \SHACKBOX\LOGS\POTA, else
 * \IC-705\POTA), made if need be (@date, @time for a new one); @date 0:
 * only a POTA folder looked for, in either place. 0 or an E_ code */
static int open_dir(uint32_t date, uint32_t time)
{
    uint32_t d;
    int r;

    if (!ic705_dir && card_open())
        return E_NOCARD;
    if (!ic705_dir)
        return E_NOCARD;
    if (dir && dir_of == ic705_dir)
        return 0;
    dir = 0;
    refs_date = 0;                      /* another card, maybe */
    if (!date) {
        r = sdp_new_dir(SDP_POTA, &d);
        return r == E_NOFILE ? sdp_old_dir(SDP_POTA, &d) : r;
    }
    if ((r = sdp_write_dir(SDP_POTA, fat_date(date), fat_time(time), &dir))) {
        dir = 0;
        return r;
    }
    dir_of = ic705_dir;
    return 0;
}

/* file @name's folder into *@in: where it is (0: \SHACKBOX's, else an
 * older card's \IC-705\POTA, so a day's log is not split), else where new
 * files go (E_NOFILE); or the card's E_ code. After open_dir with a date. */
static int where(const char *name, uint32_t *in)
{
    uint32_t cluster, size;
    int r = sdp_find(SDP_POTA, name, in, &cluster, &size);

    if (r == E_NOFILE)
        *in = dir;
    return r;
}

/* file @name of the POTA folder into a block from the heap (to free), at
 * most @max bytes read: its length into *@n; 0 none (*@why: POTA_SPOTS_*) */
static char *read_file(const char *name, uint32_t max, uint32_t *n, int *why)
{
    uint32_t in, cluster, size, room;
    char *b;

    *n = 0;
    *why = POTA_SPOTS_NOFILE;
    if (sdp_find(SDP_POTA, name, &in, &cluster, &size))  /* \SHACKBOX's, else \IC-705's */
        return 0;
    if (size > max) {
        LOGW("%s: %lu bytes, the first %lu read", name, (unsigned long)size, (unsigned long)max);
        size = max;
    }
    room = (size + 511) / 512 * 512;
    if (!room)
        room = 512;
    *why = POTA_SPOTS_NOMEM;
    if (!heap_room(room) || !(b = pvPortMalloc(room)))
        return 0;
    if (size && fat_load(cluster, size, (uint8_t *)b, room)) {
        vPortFree(b);
        *why = POTA_SPOTS_NOFILE;
        LOGW("%s: not read", name);
        return 0;
    }
    *n = size;
    return b;
}

/* the references of @date's activation files, from the first record of each */
static void refs_for(uint32_t date)
{
    char name[16];
    uint32_t n;
    int why;

    if (refs_date == date)
        return;
    refs_date = date;
    refs_n = 0;
    for (int k = 0; k < 26; k++) {
        char *b;
        struct pota_qso q;
        int at = 0;

        if (pota_file_name(name, sizeof name, date, k))
            break;
        if (!(b = read_file(name, 2048, &n, &why)))
            break;                      /* the files are made in order: none after the first missing */
        refs[k][0] = 0;
        if (pota_adif_next(b, (int)n, &at, &q))
            memcpy(refs[k], q.my_ref, sizeof refs[k]);
        vPortFree(b);
        refs_n = k + 1;
    }
}

/* the activation file's index for @ref on @date, a new one if need be; -1 none left */
static int ref_index(uint32_t date, const char *ref)
{
    refs_for(date);
    for (int k = 0; k < refs_n; k++)
        if (!strcmp(refs[k], ref))
            return k;
    if (refs_n >= 26)
        return -1;
    memcpy(refs[refs_n], ref, POTA_REF_MAX + 1);
    return refs_n++;
}

/* contact @q into its file: 0 or an E_ code */
static int write_one(const struct pota_qso *q, const char *my_call)
{
    char name[16], rec[POTA_ADIF_REC_MAX], at[32], path[48];
    uint32_t in, d;
    int k = -1, n, r;

    if ((r = open_dir(q->date, q->time)))
        return r;
    if (q->my_prog != POTA_PROG_NONE && q->my_ref[0] && (k = ref_index(q->date, q->my_ref)) < 0)
        return E_DIRFULL;
    if (pota_file_name(name, sizeof name, q->date, k))
        return E_UNUSABLE;
    if ((r = where(name, &in)) == E_NOFILE) {
        n = pota_adif_header(rec, sizeof rec);
        if (n > 0 && (r = fat_append(in, name, (const uint8_t *)rec, n, fat_date(q->date), fat_time(q->time))))
            return r;
    } else if (r) {
        return r;
    }
    n = pota_adif_record(rec, sizeof rec, q, my_call);
    if (n < 0)
        return E_UNUSABLE;
    if ((r = fat_append(in, name, (const uint8_t *)rec, n, fat_date(q->date), fat_time(q->time))))
        return r;
    LOGI("%s: %s logged", name, q->call);
    sdp_path(SDP_POTA, !sdp_new_dir(SDP_POTA, &d) && d == in ? SDP_AT_NEW : SDP_AT_OLD, at, sizeof at);
    format(path, sizeof path, "%s\\%s", at, name);
    note("%s logged to %s", q->call, path);
    return 0;
}

static int flush(void)
{
    for (;;) {
        struct pota_qso q;
        char call[POTA_CALL_MAX + 1];
        int r, have;

        taskENTER_CRITICAL();
        have = pend_n > 0 && !loading;
        if (have) {
            q = pend[0].q;
            memcpy(call, pend[0].my_call, sizeof call);
        }
        taskEXIT_CRITICAL();
        if (!have)
            return 0;
        if ((r = write_one(&q, call))) {
            note("Not written to the card (%s): kept, tried again%s", error_name(r), "");
            return r;
        }
        taskENTER_CRITICAL();
        pend_n--;
        memmove(&pend[0], &pend[1], pend_n * sizeof pend[0]);
        taskEXIT_CRITICAL();
    }
}

static int flush_queue(void)
{
    for (;;) {
        struct pota_selfspot s;
        char line[96];
        int n, r, have;

        taskENTER_CRITICAL();
        have = qpend_n > 0;
        if (have)
            s = qpend[0];
        taskEXIT_CRITICAL();
        if (!have)
            return 0;
        n = pota_queue_line(line, sizeof line, &s);
        if (n > 0) {
            uint32_t in;

            if ((r = open_dir(s.date, s.time)))
                return r;
            if ((r = where(POTA_QUEUE_FILE, &in)) && r != E_NOFILE)
                return r;
            if ((r = fat_append(in, POTA_QUEUE_FILE, (const uint8_t *)line, n, fat_date(s.date),
                                fat_time(s.time))))
                return r;
            note("Self-spot queued in %s; Wi-Fi sending not built%s", POTA_QUEUE_FILE, "");
        }
        taskENTER_CRITICAL();
        qpend_n--;
        memmove(&qpend[0], &qpend[1], qpend_n * sizeof qpend[0]);
        taskEXIT_CRITICAL();
    }
}

/* @date's files read into the page's list, a record at a time (no copy
 * of the list); the contacts not yet written added at the end. The page
 * closed meanwhile: the reading stops. */
static void load(uint32_t date)
{
    char name[16];
    uint32_t n, got = 0;
    int why, r, open;

    if ((r = open_dir(0, 0)) && r != E_NOFILE)
        note("No SD card: contacts kept in RAM only%s%s", "", "");  /* those waiting still listed */
    taskENTER_CRITICAL();
    open = mem != 0;
    if (open) {
        mem->list.n = 0;
        loading = 1;
    }
    taskEXIT_CRITICAL();
    if (!open)
        return;
    refs_date = 0;
    if (!r) {
        refs_for(date);
        for (int k = -1; k < refs_n && open; k++) {
            char *b;
            int at = 0;
            struct pota_qso q;

            if (pota_file_name(name, sizeof name, date, k) || !(b = read_file(name, POTA_ADIF_FILE_MAX, &n, &why)))
                continue;
            while (open && pota_adif_next(b, (int)n, &at, &q)) {
                if (pota_qso_ok(&q))
                    continue;
                taskENTER_CRITICAL();
                open = mem != 0;
                if (open && !pota_log_add(&mem->list, &q))
                    got++;
                taskEXIT_CRITICAL();
            }
            vPortFree(b);
        }
    }
    taskENTER_CRITICAL();
    loading = 0;
    if (mem)
        for (int i = 0; i < pend_n; i++)    /* not on the card yet */
            pota_log_add(&mem->list, &pend[i].q);
    changed();
    taskEXIT_CRITICAL();
    LOGI("%lu: %lu contacts read", (unsigned long)date, (unsigned long)got);
}

static void read_spots(int prog)
{
    struct pota_spots *got = 0;
    uint32_t n;
    char *b = 0;
    int why = POTA_SPOTS_NOCARD, st;

    if (!heap_room(sizeof *got) || !(got = pvPortMalloc(sizeof *got)))
        st = POTA_SPOTS_NOMEM;
    else if (open_dir(0, 0))
        st = ic705_dir ? POTA_SPOTS_NOFILE : POTA_SPOTS_NOCARD;
    else if (!(b = read_file(prog == POTA_PROG_SOTA ? SDP_SOTASPOT : SDP_POTASPOT, POTA_SPOT_FILE_MAX,
                             &n, &why)))
        st = why;
    else
        st = POTA_SPOTS_OK;
    if (b) {
        pota_spot_parse(prog, b, (int)n, got);  /* outside the critical section: it may be long */
        vPortFree(b);
    }
    taskENTER_CRITICAL();
    if (mem && !want_spots) {           /* still open, the other list not asked meanwhile */
        if (got && st == POTA_SPOTS_OK)
            mem->spots = *got;
        else
            memset(&mem->spots, 0, sizeof mem->spots);
        spots_state = st;
    }
    changed();
    taskEXIT_CRITICAL();
    vPortFree(got);
}

void pota_card_poll(void)
{
    uint32_t date;
    int prog;

    if (failed && xTaskGetTickCount() - failed_at < RETRY)
        return;
    failed = 0;
    if (flush() || flush_queue()) {
        failed = 1;
        failed_at = xTaskGetTickCount();
    }
    taskENTER_CRITICAL();
    date = want_date;
    want_date = 0;
    prog = want_spots;
    want_spots = 0;
    taskEXIT_CRITICAL();
    if (date)
        load(date);
    if (prog)
        read_spots(prog);
}
