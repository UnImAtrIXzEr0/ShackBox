/* wspr_rx.c's task: made when the page opens, gone when it closes, the
 * heap as it was before, the audio feed and the decoders' area let go;
 * opened again at once, the task that has not yet ended goes on. */
#include "rtos.h"
#include "../app/wspr_slot.c"
#include "../app/wspr_rx.c"

/* what wspr_rx.c takes from the rest of the program */
struct radio_state radio;
volatile uint32_t radio_want_hz;
static int audio_users, area;

void radio_audio_use(int who, int on)
{
    audio_users = on ? audio_users | who : audio_users & ~who;
}

int o705_rxmode_claim(int mode)
{
    if (area && area != mode)
        return O705_RXMODE_BUSY;
    area = mode;
    return 0;
}

int o705_rxmode_release(int mode)
{
    if (area != mode)
        return O705_RXMODE_BUSY;
    area = O705_RXMODE_NONE;
    return 0;
}

void gps_grid(char *out)
{
    out[0] = 0;
}

void settings_get(struct settings *s)
{
    memset(s, 0, sizeof *s);
}

int32_t ft8_rx_utc_ms(void)
{
    return -1;                          /* no time: the task waits */
}

int o705_wsprrx_start(void)
{
    return 0;
}

void o705_wsprrx_push(const int16_t *samples, uint32_t n)
{
}

int o705_wsprrx_finish(void)
{
    return 0;
}

int o705_wsprrx_spot(int i, struct o705_wsprrx_spot *out)
{
    return -1;
}

/* the page opened, the task run a while, the page closed */
static void test_cycles(void)
{
    size_t used = host_heap_used;
    int blocks = host_heap_blocks;

    for (int i = 0; i < 3; i++) {
        wspr_rx_on(1);
        CHECK_EQ(host_tasks_run(3), 1);
        CHECK_EQ(host_heap_used, used + STACK * sizeof(StackType_t) + sizeof(struct host_task));
        CHECK(audio_users & RADIO_AUDIO_WSPR);
        CHECK_EQ(area, O705_RXMODE_WSPR);
        wspr_rx_on(0);
        CHECK_EQ(host_tasks_run(3), 0);
        CHECK_EQ(host_heap_used, used);
        CHECK_EQ(host_heap_blocks, blocks);
        CHECK_EQ(audio_users, 0);
        CHECK_EQ(area, O705_RXMODE_NONE);
        CHECK_EQ(task, 0);
    }
    CHECK_EQ(host_heap_full, 0);
}

/* opened again before the task saw it closed: the same task goes on */
static void test_reopen(void)
{
    int made;

    wspr_rx_on(1);
    CHECK_EQ(host_tasks_run(2), 1);
    made = host_tasks_made;
    wspr_rx_on(0);
    wspr_rx_on(1);
    CHECK_EQ(host_tasks_run(3), 1);
    CHECK_EQ(host_tasks_made, made);
    CHECK(audio_users & RADIO_AUDIO_WSPR);
    wspr_rx_on(0);
    CHECK_EQ(host_tasks_run(2), 0);
    CHECK_EQ(audio_users, 0);
}

/* closed before the task ever ran: it ends at once, nothing taken */
static void test_quick(void)
{
    size_t used = host_heap_used;

    wspr_rx_on(1);
    wspr_rx_on(0);
    CHECK_EQ(host_tasks_run(2), 0);
    CHECK_EQ(host_heap_used, used);
    CHECK_EQ(audio_users, 0);
    CHECK_EQ(area, O705_RXMODE_NONE);
}

/* the heap filled until @left bytes are free: the block that does it */
static void *fill_to(size_t left)
{
    return pvPortMalloc(xPortGetFreeHeapSize() - left);
}

/* heap_room: the margin left after the block, and the block in the
 * largest free one */
static void test_heap_room(void)
{
    void *f = fill_to(1000 + HEAP_MARGIN);

    CHECK(heap_room(1000));
    CHECK(!heap_room(1001));
    host_heap_largest = 1000 + 63;
    CHECK(!heap_room(1000));
    host_heap_largest = 1000 + 64;
    CHECK(heap_room(1000));
    host_heap_largest = (size_t)-1;
    vPortFree(f);
    CHECK_EQ(host_heap_full, 0);
}

/* not the room for the task: refused and said so, nothing taken, the
 * malloc-failed hook never reached; with the room: made */
static void test_no_room(void)
{
    size_t used = host_heap_used;
    int made = host_tasks_made;
    void *f = fill_to(HEAP_TASK(STACK) + HEAP_MARGIN - 1);

    wspr_rx_on(1);
    CHECK_EQ(host_tasks_made, made);
    CHECK_EQ(st.state, WSPR_RX_NO_TASK);
    CHECK_EQ(want, 0);
    CHECK_EQ(host_tasks_run(2), 0);
    wspr_rx_on(0);
    vPortFree(f);
    host_heap_largest = STACK * sizeof(StackType_t);   /* room enough, but cut up */
    wspr_rx_on(1);
    CHECK_EQ(host_tasks_made, made);
    CHECK_EQ(st.state, WSPR_RX_NO_TASK);
    wspr_rx_on(0);
    host_heap_largest = (size_t)-1;
    CHECK_EQ(host_heap_full, 0);
    CHECK_EQ(host_heap_used, used);
    wspr_rx_on(1);
    CHECK_EQ(host_tasks_made, made + 1);
    CHECK_EQ(host_tasks_run(2), 1);
    wspr_rx_on(0);
    CHECK_EQ(host_tasks_run(2), 0);
    CHECK_EQ(host_heap_used, used);
}

int main(void)
{
    test_cycles();
    test_reopen();
    test_quick();
    test_heap_room();
    test_no_room();
    return check_done("wspr_rx");
}
