/* USB audio: see usb_audio.h, docs/USB_AUDIO.md */
#include "FreeRTOS.h"
#include "task.h"
#include "heap_room.h"
#define LOG_TAG "uac"
#include "log.h"
#include "radio.h"
#include "uac_rate.h"
#include "usb.h"
#include "usb_audio.h"

#define RING_BYTES (UAC_RING * sizeof(int16_t))

/* the ring: its buffer set and cleared under a critical section (the
 * radio task puts into it); its consumer, usb_poll's pull, is the remote
 * task, as is everything else here */
static struct uac_ring ring;
static int on;                          /* as usb_init() was told */
static int refused;                     /* ON asked, no room */
static int streaming;                   /* the feed asked for: the PC streams */
static volatile int asked = -1;         /* usb_audio_ask: -1 nothing */

/* usb_poll(), the remote task: the next packet */
static int pull(uint8_t *pkt, int max)
{
    return uac_packet(&ring, pkt, max);
}

/* the ring from the heap; 0: no room (OFF, said so) */
static int take_ring(void)
{
    int16_t *b;

    if (!heap_room(RING_BYTES) || !(b = pvPortMalloc(RING_BYTES))) {
        refused = 1;
        LOGI("USB Audio: no room for its %u bytes: OFF", (unsigned)RING_BYTES);
        return 0;
    }
    refused = 0;
    taskENTER_CRITICAL();
    uac_init(&ring, b);
    taskEXIT_CRITICAL();
    return 1;
}

static void give_ring(void)
{
    int16_t *b;

    taskENTER_CRITICAL();
    b = ring.buf;
    ring.buf = 0;                       /* usb_audio_sample sees it gone from now */
    taskEXIT_CRITICAL();
    if (b)
        vPortFree(b);
}

int usb_audio_on_of(int saved)
{
    return saved == USB_AUDIO_ON;
}

void usb_audio_load(const struct settings *s)
{
    on = usb_audio_on_of(s->usb_audio) && take_ring();
    usb_audio_enable(on, pull);
}

void usb_audio_ask(int want)
{
    asked = want != 0;
}

void usb_audio_poll(void)
{
    int a = asked, now;

    if (a >= 0) {
        asked = -1;
        if (a != on) {                  /* the PC must see the new layout */
            if (streaming) {
                streaming = 0;
                radio_audio_use(RADIO_AUDIO_USB, 0);
            }
            usb_stop();
            give_ring();
            on = a && take_ring();
            LOGI("USB Audio %s: USB detached and attached again", on ? "ON" : "OFF");
            usb_audio_enable(on, pull);
            usb_init();
        }
    }
    /* the DSP's feed while the PC streams, and only then */
    now = on && usb_audio_streaming();
    if (now != streaming) {
        streaming = now;
        if (now)
            uac_restart(&ring);         /* from now: what came before is old */
        radio_audio_use(RADIO_AUDIO_USB, now);
        LOGI("USB Audio: the PC %s the stream", now ? "opened" : "closed");
    }
}

void usb_audio_sample(int16_t s)
{
    if (!ring.buf)
        return;                         /* OFF: nothing to do, quickly */
    taskENTER_CRITICAL();
    uac_put(&ring, s);
    taskEXIT_CRITICAL();
}

void usb_audio_get(struct usb_audio_info *i)
{
    i->on = on;
    i->refused = refused;
    i->streaming = streaming;
    i->packets = ring.packets;
    i->samples = ring.samples;
    i->full_drops = ring.full_drops;
    i->stall_drops = ring.stall_drops;
    i->underruns = ring.underruns;
}
