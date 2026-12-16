/* sstv_rx.c's task and picture: made when the page opens, both gone when
 * it closes (the picture once a save asked is done), the heap as it was
 * before but for the mutex made once; the audio feed let go. */
#include "rtos.h"
#include "../fs/fat.c"
#include "../app/recfile.c"
#include "../app/sstv_rx.c"

/* what sstv_rx.c takes from the rest of the program */
struct gps_state gps;
static int audio_users;

void radio_audio_use(int who, int on)
{
    audio_users = on ? audio_users | who : audio_users & ~who;
}

void o705_sstv_rx_set(void (*start)(int mode), void (*line)(int y, const uint8_t *rgb),
                      void (*end)(int lost)) {}
void o705_sstv_rx_reset(void) {}
void o705_sstv_rx_push(const int16_t *x, uint32_t n) {}
uint32_t o705_sstv_seconds(int mode) { return 114; }

/* sstv_pd.c's (tested in test_sstv_pd.c): only the memory counts here */
void sstv_pd_init(struct sstv_pd *d, const struct sstv_pd_cb *cb) {}
void sstv_pd_reset(struct sstv_pd *d) {}
int sstv_pd_busy(const struct sstv_pd *d) { return 0; }
void sstv_pd_push(struct sstv_pd *d, const int16_t *x, uint32_t n) {}
const struct sstv_pd_mode *sstv_pd_mode(int vis) { return 0; }
int sstv_pd_rows(int vis) { return 0; }
int sstv_pd_tenths(int vis) { return 0; }

/* sstv_pic.c's (tested in test_sstv_pic.c; its <string.h> and lib.h do not
 * go together on the host) */
void sstv_rs_reset(struct sstv_rs *r) {}
int sstv_rs_put(struct sstv_rs *r, int16_t s, int16_t *out) { return 0; }
void sstv_line_565(const uint8_t *rgb, uint16_t *out, int n) {}
void sstv_bmp_blank(uint8_t *file) {}
void sstv_rd_init(struct sstv_rd *r) {}
int sstv_rd_feed(struct sstv_rd *r, const uint8_t *p, uint32_t n, uint8_t *file) { return SSTV_RD_BAD; }
void sstv_name(char *out, int n) { out[0] = 0; }
int sstv_number(const char *name) { return -1; }
int sstv_db10(uint32_t ms) { return 0; }

#define LOCK sizeof(struct host_sem)    /* the mutex: made at the first open, kept */
#define PIC  ((size_t)SSTV_BMP_BYTES)
#define PD   sizeof(struct sstv_pd)     /* the PD receiver, taken and given back with the picture */

/* opened and closed: the task, the picture and the PD receiver gone each time */
static void test_cycles(void)
{
    size_t used = host_heap_used;
    int blocks = host_heap_blocks;

    for (int i = 0; i < 3; i++) {
        sstv_rx_on(1);
        CHECK_EQ(host_tasks_run(3), 1);
        CHECK_EQ(host_heap_used, used + LOCK + PIC + PD + STACK * sizeof(StackType_t) + sizeof(struct host_task));
        CHECK(pd != 0);
        CHECK(sstv_rx_pixels() != 0);
        CHECK_EQ(audio_users, RADIO_AUDIO_SSTV);
        sstv_rx_on(0);
        CHECK_EQ(host_tasks_run(3), 0);
        CHECK_EQ(host_heap_used, used + LOCK);
        CHECK_EQ(host_heap_blocks, blocks + 1);
        CHECK_EQ(audio_users, 0);
        CHECK(!pic);
        CHECK(!pd);
        CHECK_EQ(task, 0);
    }
    CHECK_EQ(host_heap_full, 0);
}

/* closed with a save asked: the picture and the task wait for the card */
static void test_save(void)
{
    size_t used = host_heap_used;

    sstv_rx_on(1);
    CHECK_EQ(host_tasks_run(2), 1);
    sstv_rx_ask(SSTV_J_SAVE, 0);
    sstv_rx_on(0);
    CHECK_EQ(host_tasks_run(3), 1);
    CHECK(pic != 0);
    CHECK_EQ(audio_users, 0);
    sstv_rx_poll();                     /* the card's job (no card here: said so) */
    CHECK_EQ(host_tasks_run(2), 0);
    CHECK(!pic);
    CHECK_EQ(host_heap_used, used);
}

/* closed and opened again before the task saw it: the same task goes on;
 * closed before it ever ran: it ends at once */
static void test_quick(void)
{
    size_t used = host_heap_used;
    int made;

    sstv_rx_on(1);
    CHECK_EQ(host_tasks_run(2), 1);
    made = host_tasks_made;
    sstv_rx_on(0);
    sstv_rx_on(1);
    CHECK_EQ(host_tasks_run(2), 1);
    CHECK_EQ(host_tasks_made, made);
    CHECK_EQ(audio_users, RADIO_AUDIO_SSTV);
    sstv_rx_on(0);
    CHECK_EQ(host_tasks_run(2), 0);
    sstv_rx_on(1);
    sstv_rx_on(0);
    CHECK_EQ(host_tasks_run(2), 0);
    CHECK_EQ(host_heap_used, used);
    CHECK_EQ(audio_users, 0);
}

/* the heap filled until @left bytes are free: the block that does it */
static void *fill_to(size_t left)
{
    return pvPortMalloc(xPortGetFreeHeapSize() - left);
}

/* not the room for the task and its picture: refused and said so (no_mem),
 * nothing taken; the task made but then not the room for the picture: the
 * same, the malloc-failed hook never reached; with the room: both */
static void test_no_room(void)
{
    struct sstv_status s;
    size_t used = host_heap_used;
    int made = host_tasks_made;
    void *f = fill_to(HEAP_TASK(STACK) + PIC + PD + HEAP_MARGIN - 1);

    sstv_rx_on(1);
    CHECK_EQ(host_tasks_made, made);
    sstv_rx_status(&s);
    CHECK(s.no_mem);
    CHECK_EQ(host_tasks_run(2), 0);
    sstv_rx_on(0);
    vPortFree(f);
    sstv_rx_on(1);                      /* the task made; then the heap taken */
    CHECK_EQ(host_tasks_made, made + 1);
    f = fill_to(PIC + PD + HEAP_MARGIN - 1);     /* the picture's room, not the PD receiver's too */
    CHECK_EQ(host_tasks_run(2), 1);
    sstv_rx_status(&s);
    CHECK(s.no_mem);
    CHECK(!pic);
    CHECK(!pd);
    CHECK(!sstv_rx_pixels());
    sstv_rx_on(0);
    CHECK_EQ(host_tasks_run(2), 0);
    vPortFree(f);
    CHECK_EQ(host_heap_full, 0);
    CHECK_EQ(host_heap_used, used);
    sstv_rx_on(1);
    CHECK_EQ(host_tasks_run(2), 1);
    sstv_rx_status(&s);
    CHECK(!s.no_mem);
    CHECK(pic != 0);
    sstv_rx_on(0);
    CHECK_EQ(host_tasks_run(2), 0);
    CHECK_EQ(host_heap_used, used);
}

/* measured on the radio (2026-12-16): with the BBS and HOME opened once
 * (both go on running by design), 340592 bytes of the heap were in use;
 * SSTV still opens on top of that, its picture, the PD receiver and all */
#define BACKGROUND_USED 340592u

static void test_after_background(void)
{
    struct sstv_status s;
    size_t used = host_heap_used;
    void *f = pvPortMalloc(BACKGROUND_USED - used);

    CHECK(f != 0);
    sstv_rx_on(1);
    CHECK_EQ(host_tasks_run(2), 1);
    sstv_rx_status(&s);
    CHECK(!s.no_mem);
    CHECK(pic != 0);
    CHECK(pd != 0);
    sstv_rx_on(0);
    CHECK_EQ(host_tasks_run(2), 0);
    vPortFree(f);
    CHECK_EQ(host_heap_full, 0);
    CHECK_EQ(host_heap_used, used);
}

int main(void)
{
    test_cycles();
    test_save();
    test_quick();
    test_no_room();
    test_after_background();
    return check_done("sstv_rx");
}
