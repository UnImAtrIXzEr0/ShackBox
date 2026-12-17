/* RPT.CSV from the card: see rpt_file.h */
#define LOG_TAG "rpt"
#include "FreeRTOS.h"
#include "task.h"
#include "heap_room.h"
#include "fat.h"
#include "lib.h"
#include "log.h"
#include "remote.h"
#include "sd_paths.h"
#include "rpt_file.h"

/* From the heap, not the program's RAM (which has little room left): the
 * list (RPT_N entries, about 7 KB) once the page is first opened, kept;
 * the file's text only while it is parsed. */
static struct rpt *list;
static struct rpt_count count;
static int n;
static volatile int state = RPT_F_NONE;

#define BARRIER() __asm__ volatile("" ::: "memory")

void rpt_file_request(void)
{
    BARRIER();
    state = RPT_F_READING;
}

int rpt_file_state(void)
{
    int s = state;

    BARRIER();
    return s;
}

const struct rpt *rpt_file_list(int *out_n)
{
    *out_n = state == RPT_F_OK && list ? n : 0;
    return list;
}

const struct rpt_count *rpt_file_count(void)
{
    return &count;
}

static int load(void)
{
    uint32_t dir, cluster, size, room;
    char *text;
    int r;

    n = 0;
    count.found = count.bad = count.first_bad = count.dropped = 0;
    if (!ic705_dir && card_open())
        return RPT_F_NOCARD;
    if (!ic705_dir || sdp_file_dir(SDF_RPT, &dir))
        return RPT_F_NOCARD;
    if (fat_find_in(dir, RPT_FILE, 0, &cluster, &size))
        return RPT_F_NOFILE;
    if (size > RPT_FILE_MAX) {
        LOGW("%s: past %d bytes", RPT_FILE, RPT_FILE_MAX);
        return RPT_F_BIG;
    }
    if (!list && (!heap_room(sizeof *list * RPT_N) || !(list = pvPortMalloc(sizeof *list * RPT_N))))
        return RPT_F_NOMEM;
    room = (size + 511) / 512 * 512;    /* whole sectors are read */
    if (!heap_room(room + 1) || !(text = pvPortMalloc(room + 1)))
        return RPT_F_NOMEM;
    if (size && fat_load(cluster, size, (uint8_t *)text, room)) {
        vPortFree(text);
        LOGW("%s: not read", RPT_FILE);
        return RPT_F_BIG;
    }
    text[size] = 0;
    r = rpt_parse(text, list, RPT_N, &count);
    vPortFree(text);
    n = count.found;
    LOGI("%s: %d repeaters, %d lines skipped (first: line %d), %d past %d", RPT_FILE,
         count.found, count.bad, count.first_bad, count.dropped, RPT_N);
    return r == RPT_OK ? RPT_F_OK : RPT_F_EMPTY;
}

void rpt_file_poll(void)
{
    int s;

    if (state != RPT_F_READING)
        return;
    s = load();
    BARRIER();
    state = s;
}
