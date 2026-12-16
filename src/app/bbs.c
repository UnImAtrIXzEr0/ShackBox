/* The packet BBS: see bbs.h */
#undef LOG_TAG
#define LOG_TAG "bbs"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "aprs_rx.h"
#include "bbs.h"
#include "gps.h"
#include "lib.h"
#include "log.h"
#include "open705_bbs.h"
#include "radio.h"
#include "settings.h"

#if !BBS_TX_LOCKED
#error "the BBS transmits only after the bench check: nothing here can switch it on yet"
#endif

#define BAND_MS 500                     /* the band lock asked again */

struct live {
    uint32_t seq;
    struct bbs_mon mon;
    struct bbs_box box;
    char call[BBS_CALL];
    int8_t call_state;
    uint32_t hz;
    uint8_t allowed;
    uint8_t card;                       /* BBS_CARD_* */
    int16_t card_err;
    uint16_t bad_files;
};

static struct live *volatile L;         /* 0 until the page is first opened */
static SemaphoreHandle_t lock;
static volatile int listening;

static void take(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
}

static void give(int changed)
{
    if (changed)
        L->seq++;
    xSemaphoreGive(lock);
}

static uint32_t now_s(void)
{
    return (uint32_t)(xTaskGetTickCount() / configTICK_RATE_HZ);
}

/* ------------------------------------------------------------ the library's store */

/* The library's message store, the mailbox in RAM (the card behind it),
 * for o705_bbs_set_store() when the BBS is switched on one day: called
 * in the aprs task, by the library. Not given to it yet: the BBS is never
 * on (BBS_TX_LOCKED), and linking the library's BBS does not fit in RAM
 * now (bbs_mon.h, bbs_band_allowed). Indexes are oldest first. */
static int st_count(void *ctx)
{
    int n;

    take();
    n = L->box.n;
    give(0);
    return n;
}

static int st_load(void *ctx, int i, o705_bbs_msg *out)
{
    int r = -1;

    take();
    if (i >= 0 && i < L->box.n) {
        *out = L->box.msg[i];
        r = 0;
    }
    give(0);
    return r;
}

static int st_add(void *ctx, o705_bbs_msg *m)
{
    int r;

    take();
    r = bbs_box_add(&L->box, m) < 0 ? -1 : 0;
    give(!r);
    return r;
}

static int st_remove(void *ctx, int i)
{
    int r;

    take();
    r = bbs_box_remove(&L->box, i);
    give(!r);
    return r;
}

static int st_set_read(void *ctx, int i)
{
    int r;

    take();
    r = bbs_box_set_read(&L->box, i);
    give(!r);
    return r;
}

static const o705_bbs_store_ops store = { 0, st_count, st_load, st_add, st_remove, st_set_read };

const o705_bbs_store_ops *bbs_store(void)
{
    return L ? &store : 0;
}

/* ------------------------------------------------------------ the aprs task's */

/* each frame heard (inside the library's callback, on its big frame: a
 * few bytes of stack here, no library call) */
static void on_frame(const char *tnc2, int len)
{
    if (!L || !listening)
        return;
    take();
    bbs_mon_frame(&L->mon, tnc2, len, L->call, L->allowed, now_s(), gps_utc_minutes());
    give(1);
}

/* every 100 ms: who we are, the band lock (the library's BBS, when it is
 * linked, is told and asked here: o705_bbs_set_frequency, o705_bbs_allowed) */
static void on_poll(void)
{
    static int ticks;
    struct settings s;
    char call[BBS_CALL];
    int state, allowed;
    uint32_t hz;

    if (!L || ticks++ % (BAND_MS / 100))
        return;
    settings_get(&s);
    s.ft8_call[sizeof s.ft8_call - 1] = 0;
    state = bbs_call_make(s.ft8_call, bbs_ssid(&s), call);
    hz = radio.hz;
    allowed = bbs_band_allowed(hz);
    take();
    if (memcmp(call, L->call, sizeof call) || state != L->call_state || hz != L->hz ||
        allowed != L->allowed) {
        memcpy(L->call, call, sizeof call);
        L->call_state = (int8_t)state;
        L->hz = hz;
        L->allowed = (uint8_t)allowed;
        give(1);
    } else {
        give(0);
    }
}

static const struct aprs_rx_hook hook = { on_frame, on_poll };

/* ------------------------------------------------------------ the rest */

int bbs_ssid(const struct settings *s)
{
    return s->bbs_ssid >= 1 && s->bbs_ssid <= 16 ? s->bbs_ssid - 1 : BBS_SSID_DEFAULT;
}

uint8_t bbs_ssid_value(int ssid)
{
    return (uint8_t)(ssid >= 0 && ssid <= 15 ? ssid + 1 : 0);
}

void bbs_start(void)
{
    struct live *l;

    if (L)
        return;
    if (!lock && !(lock = xSemaphoreCreateMutex())) {
        LOGW("no memory");
        return;
    }
    if (!(l = pvPortMalloc(sizeof *l))) {
        LOGW("no memory (%u bytes)", (unsigned)sizeof *l);
        return;
    }
    memset(l, 0, sizeof *l);
    bbs_mon_init(&l->mon);
    bbs_box_init(&l->box);
    l->call_state = -1;
    l->card = BBS_CARD_WAIT;
    l->seq = 1;
    __asm__ volatile("" ::: "memory");  /* all in place before the others see it */
    L = l;
    listening = 1;
    aprs_rx_hook(&hook);
    aprs_rx_use(APRS_RX_BBS, 1);
    LOGI("started: %u bytes; heap free %u", (unsigned)sizeof *l, (unsigned)xPortGetFreeHeapSize());
}

int bbs_started(void)
{
    return L != 0;
}

void bbs_listen(int on)
{
    if (!L)
        return;
    listening = !!on;
    aprs_rx_use(APRS_RX_BBS, on);
    take();
    give(1);
}

int bbs_listening(void)
{
    return L && listening;
}

uint32_t bbs_seq(void)
{
    return L ? L->seq : 0;
}

void bbs_snap(struct bbs_snap *out)
{
    memset(out, 0, sizeof *out);
    if (!L)
        return;
    take();
    out->seq = L->seq;
    out->now_s = now_s();
    out->utc_min = (int16_t)gps_utc_minutes();
    out->listening = (uint8_t)listening;
    out->call_state = L->call_state;
    memcpy(out->call, L->call, sizeof out->call);
    out->hz = L->hz;
    out->allowed = L->allowed;
    out->band = (uint8_t)bbs_band_reason(L->hz, L->allowed);
    out->mon = L->mon;
    out->card = L->card;
    out->card_err = L->card_err;
    out->bad_files = L->bad_files;
    out->dropped = L->box.dropped;
    out->n_msgs = L->box.n;
    for (int i = 0; i < L->box.n && i < BBS_MSGS; i++) {
        const o705_bbs_msg *m = &L->box.msg[i];
        struct bbs_head *h = &out->head[i];

        h->number = m->number;
        h->read = m->read;
        memcpy(h->from, m->from, sizeof h->from);
        memcpy(h->to, m->to, sizeof h->to);
        memcpy(h->subject, m->subject, sizeof h->subject);
        h->from[sizeof h->from - 1] = h->to[sizeof h->to - 1] = h->subject[sizeof h->subject - 1] = 0;
    }
    give(0);
}

int bbs_get(uint16_t number, o705_bbs_msg *out)
{
    int i;

    if (!L)
        return -1;
    take();
    i = bbs_box_find(&L->box, number);
    if (i >= 0)
        *out = L->box.msg[i];
    give(0);
    return i >= 0 ? 0 : -1;
}

int bbs_delete(uint16_t number)
{
    int r;

    if (!L)
        return -1;
    take();
    r = bbs_box_remove(&L->box, bbs_box_find(&L->box, number));
    give(!r);
    return r;
}

int bbs_mark_read(uint16_t number)
{
    int r;

    if (!L)
        return -1;
    take();
    r = bbs_box_set_read(&L->box, bbs_box_find(&L->box, number));
    give(!r);
    return r;
}

/* ------------------------------------------------------------ the card */

void bbs_card_poll(void)
{
    if (!L || L->card != BBS_CARD_WAIT)
        return;
    take();
    L->card = BBS_CARD_NONE;            /* kept in RAM only */
    L->box.ready = 1;
    give(1);
}
