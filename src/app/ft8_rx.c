/* FT8 receive: see ft8_rx.h */
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "ft8_rx.h"
#include "ft8_tx.h"
#include "gps.h"
#include "log.h"
#include "open705_audio.h"
#include "open705_ft8.h"
#include "open705_rxmode.h"
#include "radio.h"

#undef LOG_TAG
#define LOG_TAG "ft8"

#define RATE       16000                /* the feed (radio_want_audio: 48 kHz / 3) */
#define RING_N     (1u << 18)           /* 16 s of it: a slot's decode must take less */
#define FAST_MS    10000                /* a decode longer: the next one in one round (finish_fast) */
#define SLOT_N     (RATE * FT8_SLOT_MS / 1000)
#define HURRY_N    (RATE * 13200 / 1000)  /* a contact on: the slot decoded this far in */
#define STACK      (40 * 1024)          /* words: 160 kB; the decode took 64-96 kB on a PC */
#define POLL_MS    20

static int16_t ring[RING_N];
static volatile uint32_t ring_w;        /* samples written */
static volatile int want;
static struct ft8_lines lines;
static struct ft8_rx_status st = { .state = FT8_RX_OFF, .last_n = -1 };
static TaskHandle_t task;

void ft8_rx_sample(int16_t s)
{
    ring[ring_w % RING_N] = s;
    __asm__ volatile("" ::: "memory");  /* the sample in place before the count */
    ring_w++;
}

void ft8_rx_on(int on)
{
    want = on;
}

static void push12k(const int16_t *x, int n)
{
    o705_ft8_push(x, (uint32_t)n);
}

static uint32_t now_ms(void)
{
    return (uint32_t)xTaskGetTickCount() * portTICK_PERIOD_MS;
}

int32_t ft8_rx_utc_ms(void)
{
    int hh, mm, ss;
    uint32_t at;

    if (!gps.on || !gps.time_ok)
        return -1;
    do {                                /* the GPS task writes them: a steady copy */
        at = gps.rmc_ms;
        hh = gps.hh, mm = gps.mm, ss = gps.ss;
    } while (at != gps.rmc_ms);
    return ft8_utc_ms(hh, mm, ss, at, now_ms());
}

static void set_state(enum ft8_rx_state s)
{
    taskENTER_CRITICAL();
    st.state = s;
    taskEXIT_CRITICAL();
}

/* the slot's decodes to the list */
static void publish(int n, uint32_t slot_s)
{
    for (int i = 0; i < n; i++) {
        struct o705_ft8_spot sp;
        struct ft8_line l;

        if (o705_ft8_spot(i, &sp))
            continue;
        memcpy(l.text, sp.text, FT8_TEXT);
        l.text[FT8_TEXT - 1] = 0;
        l.snr_db = sp.snr_db;
        l.hz = (uint16_t)(sp.freq_dhz / 10);
        l.slot_s = slot_s;
        taskENTER_CRITICAL();
        ft8_lines_put(&lines, &l);
        taskEXIT_CRITICAL();
        ft8_tx_heard(l.text, l.snr_db);  /* the contact's sequencer hears it too */
    }
}

/* a new slot from sample @first: what it is, and the receiver ready */
static void slot_begin(uint32_t first, uint32_t slot_s, int *ours, uint32_t *end)
{
    *ours = ft8_tx_ours(slot_s);        /* our own transmission: nothing to hear */
    /* a contact on: decoded at 13.2 s (the last tones end by 13.14 s), in
     * one round, so the answer is ready for the next slot's start */
    *end = first + (ft8_tx_hurry() ? HURRY_N : SLOT_N);
    o705_ft8_start();
    taskENTER_CRITICAL();
    st.state = FT8_RX_LISTENING;
    st.slot_s = slot_s;
    taskEXIT_CRITICAL();
}

static void ft8_task(void *arg)
{
    uint32_t first = 0, r = 0, end = 0, slot_s = 0;
    int on = 0, listening = 0, ours = 0, held = 0;

    (void)arg;
    portTASK_USES_FLOATING_POINT();     /* the decoder is built hard-float (VFP, NEON) */
    o705_audio_set_rate(RATE);
    if (o705_audio_add(12000, push12k) < 0)
        LOGE("no 16 to 12 kHz conversion");
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        ft8_tx_work();                  /* CQ, answer, stop: the sequencer is this task's */
        if (want != on) {
            on = want;
            listening = 0;
            radio_audio_use(RADIO_AUDIO_FT8, on);
            set_state(on ? FT8_RX_WAITING : FT8_RX_OFF);
            if (!on && held) {          /* off: the decoder's memory free for WSPR */
                o705_rxmode_release(O705_RXMODE_FT8);
                held = 0;
            }
        }
        if (!on)
            continue;
        if (!held) {                    /* the decoder's memory: WSPR may still hold it */
            if (o705_rxmode_claim(O705_RXMODE_FT8)) {
                set_state(FT8_RX_BUSY);
                continue;
            }
            held = 1;
            set_state(FT8_RX_WAITING);
        }
        if (!listening) {               /* waiting for a slot to start */
            int32_t utc = ft8_rx_utc_ms();
            int late = ft8_slot_late(utc);

            set_state(utc < 0 ? FT8_RX_NO_TIME : FT8_RX_WAITING);
            if (late < 0)
                continue;
            first = r = ft8_slot_first(ring_w, late, RATE);
            slot_s = (uint32_t)(utc - late) / 1000u;
            listening = 1;
            slot_begin(first, slot_s, &ours, &end);
        }
        {
            uint32_t w = ring_w, to;

            if (w - r > RING_N - RATE) {     /* the audio overran: this slot is gone */
                listening = 0;
                st.lost++;
                LOGW("slot %02lu:%02lu:%02lu lost: the decode was too slow", (unsigned long)(slot_s / 3600),
                     (unsigned long)(slot_s / 60 % 60), (unsigned long)(slot_s % 60));
                continue;
            }
            if (ours) {                 /* ours: past it, unheard */
                if ((int32_t)(w - (first + SLOT_N)) < 0)
                    continue;
                first = r = first + SLOT_N;
                slot_s = (slot_s + FT8_SLOT_MS / 1000) % 86400u;
                slot_begin(first, slot_s, &ours, &end);
                continue;
            }
            to = (int32_t)(w - end) >= 0 ? end : w;
            while (r != to)
                o705_audio_feed(ring[r++ % RING_N]);
            if (r != end)
                continue;
        }
        /* the slot is in: decode it, then straight on with the next, from
         * its first sample (the audio meanwhile kept in the ring) */
        {
            uint32_t t0 = now_ms(), took;
            int n, fast = st.last_ms > FAST_MS || ft8_tx_hurry();

            set_state(FT8_RX_DECODING);
            /* All rounds took 14 s a slot on the radio at the idle task's
             * priority, 7.3 s one level up [HW, 2026-12-15]: one round when
             * the last was slow, or a contact waits */
            n = fast ? o705_ft8_finish_fast() : o705_ft8_finish();
            took = now_ms() - t0;
            publish(n, slot_s);
            taskENTER_CRITICAL();
            st.last_n = n;
            st.last_ms = took;
            st.slots++;
            st.stack_free = (uint32_t)uxTaskGetStackHighWaterMark(0) * sizeof(StackType_t);
            taskEXIT_CRITICAL();
            LOGI("%02lu:%02lu:%02lu %d decoded in %lu ms (%s), %lu bytes of stack never used",
                 (unsigned long)(slot_s / 3600), (unsigned long)(slot_s / 60 % 60),
                 (unsigned long)(slot_s % 60), n, (unsigned long)took, fast ? "one round" : "all rounds",
                 (unsigned long)st.stack_free);
            ft8_tx_work();
            ft8_tx_heard_done(slot_s);
            first = r = first + SLOT_N;
            slot_s = (slot_s + FT8_SLOT_MS / 1000) % 86400u;
            if (!want)
                continue;
            slot_begin(first, slot_s, &ours, &end);
        }
    }
}

void ft8_rx_init(void)
{
    if (!task)
        xTaskCreate(ft8_task, "ft8", STACK, 0, tskIDLE_PRIORITY + 1, &task);  /* as remote, dsp, wifi: time-sliced */
}

void ft8_rx_status(struct ft8_rx_status *out)
{
    taskENTER_CRITICAL();
    *out = st;
    taskEXIT_CRITICAL();
}

void ft8_rx_audio(int16_t *out, int n)
{
    uint32_t w = ring_w;

    for (int i = 0; i < n; i++)
        out[i] = ring[(w - (uint32_t)n + (uint32_t)i) % RING_N];
}

uint32_t ft8_rx_seq(void)
{
    return lines.seq;
}

int ft8_rx_line(uint32_t i, struct ft8_line *out)
{
    int r;

    taskENTER_CRITICAL();
    r = ft8_lines_get(&lines, i, out);
    taskEXIT_CRITICAL();
    return r;
}
