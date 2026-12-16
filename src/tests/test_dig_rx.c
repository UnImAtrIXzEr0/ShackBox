/* dig_rx.c's task (CW and RTTY): made when a page starts a decoder, gone
 * when it stops, the heap as it was before and the audio feed let go;
 * started again at once, the task that has not yet ended goes on. */
#include "rtos.h"
#include "../app/dig_half.c"
#include "../app/dig_text.c"
#include "../app/dig_tune.c"
#include "../app/dig_rx.c"

/* what dig_rx.c takes from the rest of the program */
static int audio_users;

void radio_audio_use(int who, int on)
{
    audio_users = on ? audio_users | who : audio_users & ~who;
}

void o705_cw_rx_start(int sample_rate, int pitch_hz) {}
void o705_cw_rx_samples(const short *x, int n) {}
void o705_cw_on_text(o705_cw_text_cb cb) {}
int o705_cw_rx_wpm(void) { return 0; }
int o705_rtty_rx_init(int rate_hz, int baud_code, int mark_hz, int shift_hz, int reverse) { return 0; }
void o705_rtty_rx_set_usos(int on) {}
void o705_rtty_rx_push(const int16_t *x, int n) {}
int o705_rtty_rx_read(char *out, int cap) { return 0; }
int o705_rtty_rx_signal(void) { return 0; }

/* CW, then RTTY, opened and closed: nothing kept */
static void test_cycles(void)
{
    static const struct dig_rtty_cfg rc = { 0, 2125, 170, 0, 1 };
    size_t used = host_heap_used;
    int blocks = host_heap_blocks;

    for (int i = 0; i < 4; i++) {
        if (i & 1)
            dig_rx_rtty(&rc);
        else
            dig_rx_cw(700);
        CHECK_EQ(host_tasks_run(3), 1);
        CHECK_EQ(audio_users, i & 1 ? RADIO_AUDIO_RTTY : RADIO_AUDIO_CW);
        CHECK_EQ(st.mode, i & 1 ? DIG_RTTY : DIG_CW);
        dig_rx_off();
        CHECK_EQ(host_tasks_run(3), 0);
        CHECK_EQ(host_heap_used, used);
        CHECK_EQ(host_heap_blocks, blocks);
        CHECK_EQ(audio_users, 0);
        CHECK_EQ(st.mode, DIG_OFF);
        CHECK_EQ(task, 0);
    }
    dig_rx_off();                       /* off when off: nothing */
    CHECK_EQ(host_tasks_run(1), 0);
    CHECK_EQ(host_heap_full, 0);
}

/* stopped and started again before the task saw it: the same task goes
 * on; stopped before it ever ran: it ends at once */
static void test_quick(void)
{
    size_t used = host_heap_used;
    int made;

    dig_rx_cw(700);
    CHECK_EQ(host_tasks_run(2), 1);
    made = host_tasks_made;
    dig_rx_off();
    dig_rx_cw(600);
    CHECK_EQ(host_tasks_run(2), 1);
    CHECK_EQ(host_tasks_made, made);
    CHECK_EQ(audio_users, RADIO_AUDIO_CW);
    dig_rx_off();
    CHECK_EQ(host_tasks_run(2), 0);
    dig_rx_cw(700);
    dig_rx_off();
    CHECK_EQ(host_tasks_run(2), 0);
    CHECK_EQ(host_heap_used, used);
    CHECK_EQ(audio_users, 0);
}

int main(void)
{
    test_cycles();
    test_quick();
    return check_done("dig_rx");
}
