/* RECORD: see rec.h */
#define LOG_TAG "rec"
#include "FreeRTOS.h"
#include "task.h"
#include "errors.h"
#include "fat.h"
#include "gps.h"
#include "lib.h"
#include "log.h"
#include "radio.h"
#include "rec.h"
#include "remote.h"
#include "sd.h"
#include "sd_text.h"

#define DATE       0x5B87               /* 2025-12-07: without the GPS's date (as memory.c) */
#define RING_N     (1u << 17)           /* 8 s of the feed: the card's slowest moments */
#define BLOCK      65536u               /* a part written: whole clusters on any card */
#define COUNT_TURN 1024                 /* FAT entries counted a turn (as sdcard.c) */
#define MARGIN     (1024u * 1024)       /* stopped this far from a full card */
#define MAX_BYTES  0x7FFF0000u          /* 2 GB: a FAT file may be 4, players like 2 */

static int16_t ring_buf[RING_N];
static struct rec_ring ring = { ring_buf, RING_N, 0, 0, 0 };
static volatile int feeding;

/* shared with the page: under a critical section */
static struct rec_status st;
static struct rec_file list[REC_LIST];
static int asked;
static char asked_name[13];

/* the remote task's own */
static uint8_t block[BLOCK] __attribute__((aligned(4)));
static uint8_t first[512] __attribute__((aligned(4)));     /* the file's first sector */
static uint8_t sector[512] __attribute__((aligned(4)));
static uint32_t fill;                   /* bytes in block[] */
static struct fat_stream stream;
static uint32_t rec_dir;                /* \IC-705\REC's cluster, 0 none */
static int max_no;                      /* the highest RECnnnnn there */
static uint32_t count_at;               /* the free count's next cluster; 0 not counting */
static uint32_t clusters, cluster_bytes, free_clusters;
static int counted;
static volatile int in_card;            /* rec_poll at work: rec_flush keeps out */

void rec_sample(int16_t s)
{
    if (feeding)
        rec_ring_put(&ring, s);
}

void rec_ask(int job, const char *name)
{
    taskENTER_CRITICAL();
    asked = job;
    if (name)
        format(asked_name, sizeof asked_name, "%s", name);
    st.busy = job;
    taskEXIT_CRITICAL();
}

void rec_status(struct rec_status *out)
{
    taskENTER_CRITICAL();
    *out = st;
    taskEXIT_CRITICAL();
}

int rec_list(int i, struct rec_file *out)
{
    int r = -1;

    taskENTER_CRITICAL();
    if (i >= 0 && i < st.n) {
        *out = list[i];
        r = 0;
    }
    taskEXIT_CRITICAL();
    return r;
}

static void note(int error, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void note(int error, const char *fmt, ...)
{
    char t[sizeof st.note];
    va_list ap;

    va_start(ap, fmt);
    vformat(t, sizeof t, fmt, ap);
    va_end(ap);
    if (error)
        LOGW("%s (%s)", t, error_name(error));
    else
        LOGI("%s", t);
    taskENTER_CRITICAL();
    memcpy(st.note, t, sizeof t);
    st.error = error;
    taskEXIT_CRITICAL();
}

/* the GPS's date and time if it has them */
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

static void publish_free(void)
{
    uint32_t kb = sd_text_kb_of(free_clusters, cluster_bytes);

    taskENTER_CRITICAL();
    st.free_kb = kb;
    st.counted = counted;
    taskEXIT_CRITICAL();
}

static void used(uint32_t bytes, int back)
{
    uint32_t n = cluster_bytes ? (bytes + cluster_bytes - 1) / cluster_bytes : 0;

    if (back)
        free_clusters += n;
    else
        free_clusters = free_clusters > n ? free_clusters - n : 0;
    publish_free();
}

/* ------------------------------------------------------------ the list */

struct names {
    int n;
    struct rec_file f[REC_LIST];
};

/* RECORD's files, the newest (highest number) REC_LIST kept */
static void each(const char *name, uint32_t size, int is_dir, void *ctx)
{
    struct names *x = ctx;
    int no = rec_number(name), at;

    if (is_dir || no < 0)
        return;
    if (no > max_no)
        max_no = no;
    for (at = 0; at < x->n && rec_number(x->f[at].name) > no; at++)
        ;
    if (at >= REC_LIST)
        return;
    if (x->n < REC_LIST)
        x->n++;
    memmove(&x->f[at + 1], &x->f[at], (size_t)(x->n - 1 - at) * sizeof x->f[0]);
    format(x->f[at].name, sizeof x->f[at].name, "%s", name);
    x->f[at].bytes = size;
    x->f[at].seconds = 0;
}

/* a file's length: its header's, else from its size at REC_RATE */
static uint32_t length_of(const char *name, uint32_t size)
{
    uint32_t cluster, sz, lba, spc, rate = REC_RATE, data = size > REC_HEADER ? size - REC_HEADER : 0, hd;

    if (size >= REC_HEADER && !fat_find_in(rec_dir, name, 0, &cluster, &sz) &&
        fat_map(cluster, 1, &lba, 1, &spc) == 1 && !sd_read(lba, 1, sector) &&
        !rec_wav_check(sector, sizeof sector, &rate, &hd) && hd && hd <= data)
        data = hd;
    return rec_seconds(data, rate);
}

static void look(void)
{
    static struct names x;
    uint32_t size;

    x.n = 0;
    max_no = 0;
    if (fat_find_in(ic705_dir, REC_DIR, 1, &rec_dir, &size))
        rec_dir = 0;                    /* none yet: made at the first recording */
    else
        fat_dir(rec_dir, each, &x);
    for (int i = 0; i < x.n; i++)
        x.f[i].seconds = length_of(x.f[i].name, x.f[i].bytes);
    taskENTER_CRITICAL();
    memcpy(list, x.f, sizeof list);
    st.n = x.n;
    st.list_seq++;
    st.looked = 1;
    taskEXIT_CRITICAL();
}

/* the free space counted again, from the start */
static void count_start(void)
{
    fat_size(&clusters, &cluster_bytes);
    free_clusters = 0;
    counted = 0;
    count_at = 2;
    publish_free();
}

static void count_turn(void)
{
    int r = fat_count_free(&count_at, COUNT_TURN, &free_clusters);

    if (r) {
        count_at = 0;
        note(r, "free space not counted");
        return;
    }
    counted = sd_text_percent(count_at - 2, clusters);
    if (count_at >= clusters + 2) {
        count_at = 0;
        counted = 100;
    }
    publish_free();
}

/* ------------------------------------------------------------ recording */

static void feed(int on)
{
    if (on)
        rec_ring_skip(&ring);           /* from now */
    feeding = on;
    radio_audio_use(RADIO_AUDIO_REC, on);
}

/* the recording's name, given back after a failure (its empty entry) */
static void abandon(const char *why, int r)
{
    char name[13];

    feed(0);
    fat_stream_cancel(&stream);
    taskENTER_CRITICAL();
    memcpy(name, st.name, sizeof name);
    st.recording = 0;
    taskEXIT_CRITICAL();
    if (rec_dir)
        fat_done(fat_delete(rec_dir, name));   /* ours: the empty file start() made */
    note(r, "%s: %s", name, why);
    look();
}

static void start(void)
{
    uint16_t date, time;
    char name[13];
    uint32_t free_bytes;
    int r;

    if (st.recording)
        return;
    if (counted < 100) {
        note(0, "Wait: the free space is being counted");
        return;
    }
    free_bytes = free_clusters > 0xFFFFFFFFu / cluster_bytes ? 0xFFFFFFFFu : free_clusters * cluster_bytes;
    if (free_bytes < MARGIN + 2 * BLOCK) {
        note(E_FULL, "The card is full");
        return;
    }
    stamp(&date, &time);
    if (!rec_dir) {
        if ((r = fat_mkdir(ic705_dir, REC_DIR, date, time, &rec_dir))) {
            rec_dir = 0;
            note(r, "\\IC-705\\REC not made");
            return;
        }
        used(cluster_bytes, 0);
    }
    look();                             /* the highest number, as it is now */
    if (max_no >= REC_MAX_NO) {
        note(E_DIRFULL, "No names left: delete REC99999.WAV");
        return;
    }
    rec_name(name, max_no + 1);
    if ((r = fat_done(fat_write(rec_dir, name, block, 0, date, time)))) {     /* the name kept, empty */
        note(r, r == E_DIRFULL ? "The REC folder is full" : "%s not made", name);
        return;
    }
    stream.first = stream.last = stream.size = 0;
    memset(block, 0, REC_HEADER);       /* the header: its lengths at the end */
    fill = REC_HEADER;
    taskENTER_CRITICAL();
    memcpy(st.name, name, sizeof name);
    st.recording = 1;
    st.bytes = 0;
    st.lost = 0;
    taskEXIT_CRITICAL();
    ring.lost = 0;
    feed(1);
    note(0, "Recording %s", name);
    look();
}

/* block[] to the card: 0, or after a failure the recording abandoned */
static int put_block(void)
{
    int r;

    if (!stream.first)
        memcpy(first, block, sizeof first);
    if ((r = fat_stream_add(&stream, block, fill))) {
        abandon(r == E_FULL ? "the card is full, not kept" : "not written, not kept", r);
        return r;
    }
    used(fill, 0);
    fill = 0;
    return 0;
}

/* what the ring holds into block[], each full block written */
static int drain(void)
{
    uint32_t n;

    while ((n = rec_ring_take(&ring, (int16_t *)(void *)(block + fill), (BLOCK - fill) / 2))) {
        fill += n * 2;
        taskENTER_CRITICAL();
        st.bytes += n * 2;
        st.lost = ring.lost;
        taskEXIT_CRITICAL();
        if (fill == BLOCK && put_block())
            return -1;
    }
    return 0;
}

/* the end of a file being written: the rest of block[] written, the file
 * named (dated now) and its header's lengths, @bytes of samples at @rate,
 * put in; 0, or -1 after a failure (abandoned: noted, the name given back) */
static int finish(uint32_t rate, uint32_t bytes)
{
    uint16_t date, time;
    uint32_t lba, spc, cluster;
    char name[13];
    int r, patch;

    memcpy(name, st.name, sizeof name);
    patch = stream.first != 0;          /* the header already on the card */
    if (!patch)
        rec_wav_header(block, rate, bytes);
    if (fill && put_block())
        return -1;
    cluster = stream.first;
    stamp(&date, &time);
    if ((r = fat_done(fat_stream_end(&stream, rec_dir, name, date, time)))) {
        abandon("not named, not kept", r);      /* E_NOTFREED is named: kept */
        return -1;
    }
    if (patch) {                        /* the lengths into the first sector, read back */
        rec_wav_header(first, rate, bytes);
        if ((r = fat_map(cluster, 1, &lba, 1, &spc)) != 1 || (r = sd_write(lba, 1, first)) ||
            (r = sd_read(lba, 1, sector)) || (r = memcmp(sector, first, sizeof first) ? E_VERIFY : 0))
            note(r < 0 ? r : E_CHAIN, "%s: its header's lengths not written", name);
    }
    return 0;
}

static void stop(const char *why)
{
    uint32_t bytes;
    char name[13];

    if (!st.recording)
        return;
    feed(0);
    if (drain())
        return;
    bytes = st.bytes;
    memcpy(name, st.name, sizeof name);
    if (!bytes) {
        abandon("nothing heard, not kept", 0);
        return;
    }
    if (finish(REC_RATE, bytes))
        return;
    taskENTER_CRITICAL();
    st.recording = 0;
    taskEXIT_CRITICAL();
    {
        char t[12];

        rec_time(t, sizeof t, rec_seconds(bytes, REC_RATE));
        note(0, "%s kept, %s%s%s", name, t, why ? ", " : "", why ? why : "");
    }
    look();
}

static void delete(const char *name)
{
    uint32_t cluster, size;
    int r;

    if (rec_number(name) < 0 || !rec_dir)
        return;                         /* only RECORD's own, in its folder */
    if (st.recording && rec_number(name) == rec_number(st.name)) {
        note(0, "%s is being recorded", name);
        return;
    }
    if (fat_find_in(rec_dir, name, 0, &cluster, &size))
        size = 0;
    r = fat_delete(rec_dir, name);
    if (fat_done(r))
        note(r, "%s not deleted", name);
    else {
        if (size && !r)
            used(size, 1);              /* not if E_NOTFREED: lost until a disk check */
        note(0, "%s deleted", name);
    }
    look();
}

void rec_poll(void)
{
    int job;
    char name[13];

    in_card = 1;
    taskENTER_CRITICAL();
    job = asked;
    asked = REC_NONE;
    memcpy(name, asked_name, sizeof name);
    st.open = ic705_dir != 0;
    taskEXIT_CRITICAL();
    if (!ic705_dir) {
        if (st.recording) {
            feed(0);
            stream.first = stream.last = stream.size = 0;      /* the card gone: nothing to give back */
            taskENTER_CRITICAL();
            st.recording = 0;
            taskEXIT_CRITICAL();
            note(E_NOCARD, "The card is gone: the recording is lost");
        }
        if (job) {
            taskENTER_CRITICAL();
            st.busy = REC_NONE;
            taskEXIT_CRITICAL();
        }
        in_card = 0;
        return;
    }
    switch (job) {
    case REC_LOOK:
        look();
        if (!st.recording)
            count_start();
        break;
    case REC_START:
        start();
        break;
    case REC_STOP:
        stop(0);
        break;
    case REC_DELETE:
        delete(name);
        break;
    default:
        break;
    }
    if (job) {
        taskENTER_CRITICAL();
        if (!asked)
            st.busy = REC_NONE;
        taskEXIT_CRITICAL();
    }
    if (st.recording && !drain()) {
        uint32_t left = free_clusters > 0xFFFFFFFFu / cluster_bytes ? 0xFFFFFFFFu
                                                                    : free_clusters * cluster_bytes;

        if (left < MARGIN + BLOCK)
            stop("the card is full");
        else if (st.bytes >= MAX_BYTES)
            stop("2 GB, the longest");
    }
    if (count_at && !st.recording)
        count_turn();
    in_card = 0;
}

void rec_flush(void)
{
    if (st.recording && !in_card)
        stop("switched off");
}
