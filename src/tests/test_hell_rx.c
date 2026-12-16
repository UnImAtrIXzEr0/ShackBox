/* hell_rx.c's task: made when the page starts the receiver, gone when the
 * page closes, the heap as it was before and the audio feed let go;
 * started again at once, the task that has not yet ended goes on. */
#include "rtos.h"
#include "../app/dig_half.c"
#include "../app/hell_rx.c"

/* what hell_rx.c takes from the rest of the program */
static int audio_users;

void radio_audio_use(int who, int on)
{
    audio_users = on ? audio_users | who : audio_users & ~who;
}

int o705_hell_rx_init(int rate_hz, int tone_hz) { return 0; }
void o705_hell_rx_slip(void) {}
void o705_hell_rx_push(const int16_t *x, int n) {}
int o705_hell_rx_read(uint8_t *out, int max_cols) { return 0; }
int o705_hell_rx_signal(void) { return 0; }
int o705_hell_rx_lost(void) { return 0; }
int o705_hellt_rx_init(int rate_hz, int tone_hz) { return 0; }
void o705_hellt_rx_slip(void) {}
void o705_hellt_rx_push(const int16_t *x, int n) {}
int o705_hellt_rx_read(uint8_t *out, int max_cols) { return 0; }
int o705_hellt_rx_signal(void) { return 0; }
int o705_hellt_rx_lost(void) { return 0; }

/* Feld Hell, then the tall one, opened and closed: nothing kept */
static void test_cycles(void)
{
    size_t used = host_heap_used;
    int blocks = host_heap_blocks;

    for (int i = 0; i < 4; i++) {
        hell_rx_start(i & 1 ? HELL_TALL : HELL_FELD, 980);
        CHECK_EQ(host_tasks_run(3), 1);
        CHECK_EQ(audio_users, RADIO_AUDIO_HELL);
        CHECK_EQ(st.mode, i & 1 ? HELL_TALL : HELL_FELD);
        hell_rx_off();
        CHECK_EQ(host_tasks_run(3), 0);
        CHECK_EQ(host_heap_used, used);
        CHECK_EQ(host_heap_blocks, blocks);
        CHECK_EQ(audio_users, 0);
        CHECK_EQ(st.mode, HELL_OFF);
        CHECK_EQ(task, 0);
    }
    hell_rx_off();                      /* off when off: nothing */
    CHECK_EQ(host_tasks_run(1), 0);
    CHECK_EQ(host_heap_full, 0);
}

/* stopped and started again before the task saw it: the same task goes
 * on; stopped before it ever ran: it ends at once */
static void test_quick(void)
{
    size_t used = host_heap_used;
    int made;

    hell_rx_start(HELL_FELD, 980);
    CHECK_EQ(host_tasks_run(2), 1);
    made = host_tasks_made;
    hell_rx_off();
    hell_rx_start(HELL_FELD, 1000);
    CHECK_EQ(host_tasks_run(2), 1);
    CHECK_EQ(host_tasks_made, made);
    CHECK_EQ(audio_users, RADIO_AUDIO_HELL);
    hell_rx_off();
    CHECK_EQ(host_tasks_run(2), 0);
    hell_rx_start(HELL_FELD, 980);
    hell_rx_off();
    CHECK_EQ(host_tasks_run(2), 0);
    CHECK_EQ(host_heap_used, used);
    CHECK_EQ(audio_users, 0);
}

/* the heap filled until @left bytes are free: the block that does it */
static void *fill_to(size_t left)
{
    return pvPortMalloc(xPortGetFreeHeapSize() - left);
}

/* not the room for the task: refused and said so (no_mem), nothing taken,
 * the malloc-failed hook never reached; with the room: made */
static void test_no_room(void)
{
    struct hell_rx_status s;
    size_t used = host_heap_used;
    int made = host_tasks_made;
    void *f = fill_to(HEAP_TASK(STACK) + HEAP_MARGIN - 1);

    hell_rx_start(HELL_FELD, 980);
    CHECK_EQ(host_tasks_made, made);
    hell_rx_status(&s);
    CHECK(s.no_mem);
    CHECK_EQ(host_tasks_run(2), 0);
    CHECK_EQ(audio_users, 0);
    vPortFree(f);
    host_heap_largest = STACK * sizeof(StackType_t);   /* room enough, but cut up */
    hell_rx_start(HELL_FELD, 980);
    CHECK_EQ(host_tasks_made, made);
    host_heap_largest = (size_t)-1;
    CHECK_EQ(host_heap_full, 0);
    CHECK_EQ(host_heap_used, used);
    hell_rx_start(HELL_FELD, 980);
    hell_rx_status(&s);
    CHECK(!s.no_mem);
    CHECK_EQ(host_tasks_run(2), 1);
    hell_rx_off();
    CHECK_EQ(host_tasks_run(2), 0);
    CHECK_EQ(host_heap_used, used);
}

int main(void)
{
    test_cycles();
    test_quick();
    test_no_room();
    return check_done("hell_rx");
}
