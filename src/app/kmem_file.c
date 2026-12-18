/* KEYER.TXT on the card: see kmem_file.h */
#define LOG_TAG "kmem"
#include "FreeRTOS.h"
#include "task.h"
#include "heap_room.h"
#include "fat.h"
#include "lib.h"
#include "log.h"
#include "remote.h"
#include "sd_paths.h"
#include "kmem_file.h"

#define DATE 0x5B87                     /* 2025-12-07: no clock yet (as memory.c) */

static struct {
    char *buf;                          /* lent by the GUI task; 0 cancelled */
    int cap, n;
    int write;                          /* 1 write buf[0..n), 0 read into it */
    volatile int state;
} f;

void kmem_file_read(char *buf, int cap)
{
    taskENTER_CRITICAL();
    f.buf = buf;
    f.cap = cap;
    f.n = 0;
    f.write = 0;
    f.state = KMEM_F_BUSY;
    taskEXIT_CRITICAL();
}

void kmem_file_write(const char *buf, int n)
{
    taskENTER_CRITICAL();
    f.buf = (char *)buf;
    f.cap = n;
    f.n = n;
    f.write = 1;
    f.state = KMEM_F_BUSY;
    taskEXIT_CRITICAL();
}

int kmem_file_state(void)
{
    return f.state;
}

int kmem_file_len(void)
{
    return f.state == KMEM_F_READ ? f.n : 0;
}

void kmem_file_cancel(void)
{
    taskENTER_CRITICAL();
    f.buf = 0;
    if (f.state == KMEM_F_BUSY)
        f.state = KMEM_F_NONE;
    taskEXIT_CRITICAL();
}

/* the file into a buffer of our own, then into the lent one if it is
 * still lent: the card's wait never holds the GUI task's buffer */
static int read_file(uint32_t dir, int cap, int *n)
{
    uint32_t cluster, size, room;
    char *t;
    int s = KMEM_F_READ;

    if (fat_find_in(dir, KEYER_FILE, 0, &cluster, &size))
        return KMEM_F_NOFILE;
    if ((int)size >= cap)
        return KMEM_F_BIG;
    room = (size + 511) / 512 * 512;
    if (!heap_room(room + 1) || !(t = pvPortMalloc(room + 1)))
        return KMEM_F_BIG;
    if (size && fat_load(cluster, size, (uint8_t *)t, room))
        s = KMEM_F_NOCARD;
    taskENTER_CRITICAL();
    if (s == KMEM_F_READ && f.buf && f.state == KMEM_F_BUSY) {
        memcpy(f.buf, t, size);
        f.buf[size] = 0;
    }
    taskEXIT_CRITICAL();
    vPortFree(t);
    *n = (int)size;
    return s;
}

/* the text to the card, from a copy of our own (fat_write wants it
 * aligned, and the GUI task may close the page meanwhile) */
static int write_file(uint32_t dir)
{
    char *t;
    int n, r;

    taskENTER_CRITICAL();
    n = f.buf ? f.n : -1;
    taskEXIT_CRITICAL();
    if (n < 0 || !heap_room((size_t)n + 4) || !(t = pvPortMalloc((size_t)n + 4)))
        return KMEM_F_FAILED;
    taskENTER_CRITICAL();
    if (f.buf)
        memcpy(t, f.buf, (unsigned)n);
    else
        n = -1;
    taskEXIT_CRITICAL();
    r = n < 0 ? -1 : fat_done(fat_write(dir, KEYER_FILE, (const uint8_t *)t, (uint32_t)n, DATE, 0));
    vPortFree(t);
    if (r)
        LOGW("%s: not written (%d)", KEYER_FILE, r);
    return r ? KMEM_F_FAILED : KMEM_F_SAVED;
}

void kmem_file_poll(void)
{
    uint32_t dir;
    int s, n = 0;

    if (f.state != KMEM_F_BUSY)
        return;
    if ((!ic705_dir && card_open()) || !ic705_dir || sdp_file_dir(SDF_KEYER, &dir))
        s = KMEM_F_NOCARD;
    else if (f.write)
        s = write_file(dir);
    else
        s = read_file(dir, f.cap, &n);
    taskENTER_CRITICAL();
    if (f.state == KMEM_F_BUSY && f.buf) {
        f.n = s == KMEM_F_READ ? n : f.n;
        f.state = s;
    }
    taskEXIT_CRITICAL();
}
