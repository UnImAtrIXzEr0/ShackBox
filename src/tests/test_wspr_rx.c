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

int sbx_rxmode_claim(int mode)
{
    if (area && area != mode)
        return SBX_RXMODE_BUSY;
    area = mode;
    return 0;
}

int sbx_rxmode_release(int mode)
{
    if (area != mode)
        return SBX_RXMODE_BUSY;
    area = SBX_RXMODE_NONE;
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

/* the feed: FT8's ring (ft8_rx.h), nothing in it */
static int16_t feed[FT8_RX_RING_N];

uint32_t ft8_rx_ring_w(void)
{
    return 0;
}

const int16_t *ft8_rx_ring(void)
{
    return feed;
}

void ft8_rx_audio(int16_t *out, int n)
{
    memset(out, 0, (size_t)n * sizeof *out);
}

int sbx_wsprrx_start(void)
{
    return 0;
}

void sbx_wsprrx_push(const int16_t *samples, uint32_t n)
{
}

int sbx_wsprrx_finish(void)
{
    return 0;
}

int sbx_wsprrx_spot(int i, struct sbx_wsprrx_spot *out)
{
    return -1;
}

/* MarsChat: the decoder's frames of the last slot, and what was done with
 * them */
static struct sbx_wsprrx_frame mc_frames[3];
static int mc_n, mc_bad = -1;           /* frames; one that cannot be read */
static struct {
    uint8_t bits[7];
    int32_t freq_dhz;
    int16_t snr_db, dt_ds;
    uint32_t slot_s;
} mc_heard[8];
static int mc_heard_n, mc_ends, mc_cyrillic = -1;
static uint32_t mc_end_s;
static struct sbx_marschat_station mc_st[SBX_MARSCHAT_STATIONS];

int sbx_wsprrx_mc_count(void)
{
    return mc_n;
}

int sbx_wsprrx_mc_frame(int i, struct sbx_wsprrx_frame *out)
{
    if (i < 0 || i >= mc_n || i == mc_bad)
        return -1;
    *out = mc_frames[i];
    return 0;
}

int sbx_marschat_heard(const uint8_t *bits, int32_t freq_dhz, int16_t snr_db, int16_t dt_ds, uint32_t slot_s)
{
    if (mc_heard_n < 8) {
        memcpy(mc_heard[mc_heard_n].bits, bits, 7);
        mc_heard[mc_heard_n].freq_dhz = freq_dhz;
        mc_heard[mc_heard_n].snr_db = snr_db;
        mc_heard[mc_heard_n].dt_ds = dt_ds;
        mc_heard[mc_heard_n].slot_s = slot_s;
    }
    mc_heard_n++;
    return 1;
}

void sbx_marschat_slot_end(uint32_t slot_s)
{
    mc_ends++;
    mc_end_s = slot_s;
}

void sbx_marschat_show_cyrillic(int on)
{
    mc_cyrillic = on;
}

uint32_t sbx_marschat_changes(void)
{
    return (uint32_t)mc_heard_n;
}

int sbx_marschat_msg(int i, struct sbx_marschat_msg *out)
{
    return -1;
}

int sbx_marschat_station(int i, struct sbx_marschat_station *out)
{
    if (i < 0 || i >= SBX_MARSCHAT_STATIONS || !mc_st[i].label)
        return -1;
    *out = mc_st[i];
    return 0;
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
        CHECK_EQ(area, SBX_RXMODE_WSPR);
        wspr_rx_on(0);
        CHECK_EQ(host_tasks_run(3), 0);
        CHECK_EQ(host_heap_used, used);
        CHECK_EQ(host_heap_blocks, blocks);
        CHECK_EQ(audio_users, 0);
        CHECK_EQ(area, SBX_RXMODE_NONE);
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
    CHECK_EQ(area, SBX_RXMODE_NONE);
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

/* a slot's MarsChat frames: each given with the slot's start, one that
 * cannot be read skipped, then the slot's end; none: the end only */
static void test_marschat_frames(void)
{
    mc_n = 3;
    mc_bad = 1;
    for (int i = 0; i < 3; i++) {
        memset(&mc_frames[i], 0, sizeof mc_frames[i]);
        mc_frames[i].bits[0] = (uint8_t)(0x80 | i);
        mc_frames[i].bits[6] = 0xC0;
        mc_frames[i].freq_dhz = 15000 + 10 * i;
        mc_frames[i].snr_db = (int16_t)(-20 - i);
        mc_frames[i].dt_ds = (int16_t)i;
    }
    mc_heard_n = mc_ends = 0;
    CHECK_EQ(publish_mc(7200), 2);
    CHECK_EQ(mc_heard_n, 2);
    CHECK_EQ(mc_heard[0].bits[0], 0x80);
    CHECK_EQ(mc_heard[0].bits[6], 0xC0);
    CHECK_EQ(mc_heard[1].bits[0], 0x82);
    CHECK_EQ(mc_heard[1].freq_dhz, 15020);
    CHECK_EQ(mc_heard[1].snr_db, -22);
    CHECK_EQ(mc_heard[1].dt_ds, 2);
    CHECK_EQ(mc_heard[0].slot_s, 7200);
    CHECK_EQ(mc_heard[1].slot_s, 7200);
    CHECK_EQ(mc_ends, 1);
    CHECK_EQ(mc_end_s, 7200);
    CHECK_EQ(wspr_rx_mc_changes(), 2);
    mc_n = 0;
    CHECK_EQ(publish_mc(7320), 0);
    CHECK_EQ(mc_heard_n, 2);
    CHECK_EQ(mc_ends, 2);
    CHECK_EQ(mc_end_s, 7320);
    mc_bad = -1;
}

/* a station found by its label, not its place */
static void test_marschat_station(void)
{
    struct sbx_marschat_station s;

    memset(mc_st, 0, sizeof mc_st);
    mc_st[2].label = 5;
    mc_st[2].freq_dhz = 15010;
    mc_st[4].label = 7;
    CHECK_EQ(wspr_rx_mc_station(5, &s), 0);
    CHECK_EQ(s.freq_dhz, 15010);
    CHECK_EQ(wspr_rx_mc_station(7, &s), 0);
    CHECK_EQ(s.label, 7);
    CHECK_EQ(wspr_rx_mc_station(6, &s), -1);
}

/* the task tells the decoder the screen has no Cyrillic letters */
static void test_marschat_latin(void)
{
    mc_cyrillic = -1;
    wspr_rx_on(1);
    CHECK_EQ(host_tasks_run(2), 1);
    CHECK_EQ(mc_cyrillic, 0);
    wspr_rx_on(0);
    CHECK_EQ(host_tasks_run(2), 0);
}

int main(void)
{
    test_marschat_frames();
    test_marschat_station();
    test_marschat_latin();
    test_cycles();
    test_reopen();
    test_quick();
    test_heap_room();
    test_no_room();
    return check_done("wspr_rx");
}
