/* The mode detector on the radio: see autoid_rx.h */
#include "FreeRTOS.h"
#include "task.h"
#include "autoid_rx.h"
#include "board.h"
#include "ft8_rx.h"
#include "heap_room.h"
#include "log.h"
#include "open705_detect.h"
#include "open705_rxmode.h"
#include "radio.h"
#include "sstv_pic.h"
#include "wspr_rx.h"

#undef LOG_TAG
#define LOG_TAG "autoid"

#define RING_N  8192u                   /* 0.5 s of the 16 kHz feed */
#define KEEP_N  (RING_N / 2)            /* fallen behind: this much kept */
#define BLK     240                     /* 20 ms at 12 kHz to the detector at a time */
#define POLL_MS 20
/* words: 8 kB, as the SSTV task's. The detector's state is all in the
 * work area (no big frames); its deepest calls are its transforms and
 * libm's sinf / cosf (the twiddles, made once a claim), whose worst is
 * rem_pio2_large's 648 bytes. Not measured on the radio: the status keeps
 * what was never used (console "autoid"). */
#define STACK   2048

static int16_t ring[RING_N];
static volatile uint32_t ring_w;
static int16_t blk[BLK];
static struct sstv_rs rs;
static TaskHandle_t task;
static volatile int want_run = AID_OFF;
static struct autoid_rx_status st = { .run = AID_OFF, .code = -1 };    /* shared: under a critical section */

void autoid_rx_sample(int16_t s)
{
    ring[ring_w % RING_N] = s;
    __asm__ volatile("" ::: "memory");  /* the sample in place before the count */
    ring_w++;
}

/* the receiver now: its dial (with RIT), mode, side and passband */
struct heard {
    uint32_t dial;
    int mode;
    struct autoid_side side;
    int pb_lo, pb_hi;
};

static void heard_now(struct heard *h)
{
    h->dial = radio.hz + (radio.rit_on ? (uint32_t)radio.rit : 0);
    h->mode = radio.mode;
    if (!radio_rx_side(&h->side.carrier, &h->side.lower, &h->side.bfo))
        h->side.carrier = h->side.lower = h->side.bfo = 0;
    if (!radio_rx_passband(&h->pb_lo, &h->pb_hi))
        h->pb_lo = h->pb_hi = 0;
}

static int same(const struct heard *a, const struct heard *b)
{
    return a->dial == b->dial && a->mode == b->mode && a->side.carrier == b->side.carrier &&
           a->side.lower == b->side.lower && a->side.bfo == b->side.bfo && a->pb_lo == b->pb_lo &&
           a->pb_hi == b->pb_hi;
}

/* FT8 / FT4 (its page or background) or WSPR wants the work area: the
 * detector gives way at once, whatever the gui last said (it may not be
 * updating: another screen loaded) */
static int others_want(void)
{
    struct ft8_rx_status f;

    ft8_rx_status(&f);
    return f.state != FT8_RX_OFF || wspr_rx_wanted();
}

static uint32_t stack_free(void)
{
    return (uint32_t)uxTaskGetStackHighWaterMark(0) * sizeof(StackType_t);
}

static void set_held(int held)
{
    taskENTER_CRITICAL();
    st.held = held;
    taskEXIT_CRITICAL();
}

/* the six seconds' answer, of the audio heard as @h */
static void answer(const struct heard *h, uint32_t us)
{
    int conf = 0, f = 0, sh = 0, code = o705_detect_result(&conf, &f, &sh);

    taskENTER_CRITICAL();
    st.code = code;
    st.confidence = conf;
    st.freq_hz = f;
    st.shift_hz = sh;
    st.dial_hz = h->dial;
    st.mode = h->mode;
    st.side = h->side;
    st.pb_lo = h->pb_lo;
    st.pb_hi = h->pb_hi;
    st.windows++;
    st.last_us = us;
    if (us > st.worst_us)
        st.worst_us = us;
    st.stack_free = stack_free();
    st.seq++;
    taskEXIT_CRITICAL();
    LOGD("code %d (%d), %d Hz, shift %d, on %lu: %lu us", code, conf, f, sh, (unsigned long)h->dial,
         (unsigned long)us);
}

/* a block to the detector; its analysis timed when it ends a window */
static void push(const struct heard *h, int n)
{
    uint32_t t = ticks();

    if (o705_detect_push(blk, n) == 1)
        answer(h, (ticks() - t) / (TICKS_PER_MS / 1000));
}

/* off: its handle let go first (in the critical section that reads the
 * request), so that autoid_rx_want makes a new one from then on */
static int leave(void)
{
    int bye;

    taskENTER_CRITICAL();
    bye = want_run == AID_OFF;
    if (bye) {
        task = 0;
        st.task = 0;
        st.run = AID_OFF;
    }
    taskEXIT_CRITICAL();
    return bye;
}

static void autoid_task(void *arg)
{
    struct heard was = { 0 }, now;
    uint32_t r = 0;
    int held = 0, n = 0;

    (void)arg;
    portTASK_USES_FLOATING_POINT();     /* the detector is built hard-float */
    for (;;) {
        int run;

        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        run = want_run;
        if (run == AID_RUN && !autoid_mode_ok(radio.mode))
            run = AID_MODE;
        if (run == AID_RUN && others_want())
            run = AID_BUSY;
        taskENTER_CRITICAL();
        st.run = run;
        taskEXIT_CRITICAL();
        if (run != AID_RUN) {           /* the area let go at once: FT8 or WSPR may want it */
            if (held) {
                o705_rxmode_release(O705_RXMODE_DETECT);
                radio_audio_use(RADIO_AUDIO_AUTOID, 0);
                held = 0;
                set_held(0);
            }
            if (run == AID_OFF && leave())
                break;
            continue;
        }
        if (!held) {                    /* a claim: the six seconds from empty */
            if (o705_rxmode_claim(O705_RXMODE_DETECT))
                continue;               /* another has it: radio_ui says BUSY soon */
            held = 1;
            set_held(1);
            radio_audio_use(RADIO_AUDIO_AUTOID, 1);
            heard_now(&was);
            sstv_rs_reset(&rs);
            n = 0;
            r = ring_w;                 /* from now: nothing heard before */
        }
        heard_now(&now);
        if (!same(&now, &was)) {        /* retuned: what is in is of another dial */
            was = now;
            o705_detect_reset();
            sstv_rs_reset(&rs);
            n = 0;
            r = ring_w;
            continue;
        }
        {
            uint32_t w = ring_w, lost = 0;
            int16_t y;

            if (w - r > RING_N - BLK * 2) {     /* fallen behind: the oldest gone */
                lost = w - r - KEEP_N;
                r = w - KEEP_N;
            }
            while (r != w) {
                if (!sstv_rs_put(&rs, ring[r++ % RING_N], &y))
                    continue;
                blk[n++] = y;
                if (n == BLK) {
                    push(&was, n);
                    n = 0;
                }
            }
            if (lost) {                 /* a gap: the six seconds from it, not across it */
                o705_detect_reset();
                sstv_rs_reset(&rs);
                n = 0;
                taskENTER_CRITICAL();
                st.lost += lost;
                taskEXIT_CRITICAL();
            }
        }
    }
    vTaskDelete(0);                     /* the stack back to the heap (the idle task frees it) */
}

void autoid_rx_want(int run)
{
    int make;

    taskENTER_CRITICAL();
    want_run = run;
    make = run != AID_OFF && !task;
    taskEXIT_CRITICAL();
    if (!make)
        return;
    if (!heap_room(HEAP_TASK(STACK)) ||
        xTaskCreate(autoid_task, "autoid", STACK, 0, tskIDLE_PRIORITY + 1, &task) != pdPASS) {
        task = 0;
        taskENTER_CRITICAL();
        st.no_mem = 1;
        taskEXIT_CRITICAL();
        return;
    }
    taskENTER_CRITICAL();
    st.task = 1;
    st.no_mem = 0;
    taskEXIT_CRITICAL();
}

void autoid_rx_status(struct autoid_rx_status *out)
{
    taskENTER_CRITICAL();
    *out = st;
    taskEXIT_CRITICAL();
}
