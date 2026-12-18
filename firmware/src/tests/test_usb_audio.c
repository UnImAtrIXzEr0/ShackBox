/* app/usb_audio.c: SET > Function > USB Audio (docs/USB_AUDIO.md), with
 * the USB driver and the radio stood in for. The saved byte: ON only for
 * exactly 1. OFF: nothing from the heap, nothing asked of the DSP's feed,
 * the driver told OFF, samples ignored. ON: the ring's 4 KB from the heap
 * (refused when the heap has not the room: OFF, said so), the driver told
 * ON with the packer; the feed asked for only while the PC has the stream
 * open, and given back when it closes; samples from the feed to the PC's
 * packets in order. Turning it on and off detaches and attaches the cable
 * once each time, the ring given back when OFF. */
#include "rtos.h"
#include "host.h"
#include "../app/uac_rate.c"
#include "../app/usb_audio.c"

/* ---------------------------------------------- the driver, stood in for */

static int drv_asked = -1;              /* usb_audio_enable's @on */
static int (*drv_pull)(uint8_t *pkt, int max);
static int drv_running = 1, drv_on, drv_streaming;
static int stops, inits;
static int audio_users;
static int civ_enabled;

void usb_audio_enable(int on, int (*pull)(uint8_t *pkt, int max))
{
    drv_asked = on;
    drv_pull = pull;
}

int usb_audio_on(void)
{
    return drv_running && drv_on;
}

int usb_audio_streaming(void)
{
    return drv_running && drv_on && drv_streaming;
}

void usb_stop(void)
{
    stops++;
    drv_running = 0;
    drv_streaming = 0;
}

void usb_init(void)
{
    inits++;
    drv_running = 1;
    drv_on = drv_asked;
}

void usb_civ_enable(int on)
{
    civ_enabled = on;
}

void radio_audio_use(int who, int on)
{
    audio_users = on ? audio_users | who : audio_users & ~who;
}

void log_write(enum log_level level, const char *tag, const char *fmt, ...)
{
    (void)level, (void)tag, (void)fmt;
}

/* ------------------------------------------------------------- checks */

static void load(int saved)
{
    struct settings s = { 0 };

    s.usb_audio = (uint8_t)saved;
    usb_audio_load(&s);
    drv_on = drv_asked;                 /* usb_init() follows in the remote task */
}

static void test_saved_byte(void)
{
    CHECK_EQ(USB_AUDIO_ON, 1);
    CHECK_EQ(usb_audio_on_of(1), 1);
    for (int v = 0; v < 256; v++)
        if (v != 1)
            CHECK_EQ(usb_audio_on_of(v), 0);
}

static void test_off(void)
{
    static const int vals[] = { 0, 2, 0x81, 0xFF };
    struct usb_audio_info u;

    for (unsigned k = 0; k < sizeof vals / sizeof vals[0]; k++) {
        load(vals[k]);
        CHECK_EQ(drv_asked, 0);
        CHECK_EQ(host_heap_blocks, 0);
        usb_audio_sample(1234);         /* ignored */
        drv_streaming = 1;              /* (could not be, without the function) */
        usb_audio_poll();
        CHECK_EQ(audio_users, 0);       /* the feed never asked for */
        usb_audio_get(&u);
        CHECK(!u.on && !u.refused && !u.streaming);
        drv_streaming = 0;
    }
}

static void test_on(void)
{
    struct usb_audio_info u;
    uint8_t p[UAC_MAX_BYTES];
    int got = 0, b;
    uint16_t want = 0;

    load(1);
    CHECK_EQ(drv_asked, 1);
    CHECK(drv_pull != 0);
    CHECK_EQ(host_heap_blocks, 1);
    CHECK_EQ((int)host_heap_used, UAC_RING * 2);
    usb_audio_poll();                   /* not streaming: no feed */
    CHECK_EQ(audio_users, 0);
    usb_audio_sample(7);                /* before the stream: dropped at its start */

    drv_streaming = 1;                  /* the PC opens the stream */
    usb_audio_poll();
    CHECK_EQ(audio_users, RADIO_AUDIO_USB);
    usb_audio_get(&u);
    CHECK(u.on && u.streaming);
    CHECK_EQ(drv_pull(p, sizeof p), 0);     /* filling */
    for (int i = 0; i < UAC_TARGET + 64; i++)
        usb_audio_sample((int16_t)i);
    while ((b = drv_pull(p, sizeof p)) > 0) {
        for (int i = 0; i < b; i += 2) {
            CHECK_EQ((uint16_t)(p[i] | p[i + 1] << 8), want);
            want++;
        }
        got += b / 2;
        CHECK((b >= 30 && b <= 34) || got == UAC_TARGET + 64);
    }
    CHECK_EQ(got, UAC_TARGET + 64);
    usb_audio_get(&u);
    CHECK_EQ(u.samples, UAC_TARGET + 64);

    drv_streaming = 0;                  /* the PC closes it: the feed given back */
    usb_audio_poll();
    CHECK_EQ(audio_users, 0);
    usb_audio_poll();
    CHECK_EQ(audio_users, 0);
    usb_audio_ask(0);                   /* OFF again: the ring given back */
    usb_audio_poll();
    CHECK_EQ(host_heap_blocks, 0);
}

static void test_switching(void)
{
    int s0, i0;

    load(1);
    drv_streaming = 1;
    usb_audio_poll();
    CHECK_EQ(audio_users, RADIO_AUDIO_USB);
    s0 = stops, i0 = inits;
    usb_audio_ask(0);                   /* OFF from the menu */
    usb_audio_poll();
    CHECK_EQ(stops, s0 + 1);
    CHECK_EQ(inits, i0 + 1);
    CHECK_EQ(drv_asked, 0);
    CHECK_EQ(audio_users, 0);
    CHECK_EQ(host_heap_blocks, 0);      /* the ring given back */
    usb_audio_sample(5);                /* no ring: nothing */
    usb_audio_ask(0);                   /* as it is: nothing done */
    usb_audio_poll();
    CHECK_EQ(stops, s0 + 1);
    usb_audio_ask(1);                   /* ON again */
    usb_audio_poll();
    CHECK_EQ(stops, s0 + 2);
    CHECK_EQ(inits, i0 + 2);
    CHECK_EQ(drv_asked, 1);
    CHECK_EQ(host_heap_blocks, 1);
    CHECK_EQ(civ_enabled, 0);           /* the CI-V port's switch not touched */
    drv_streaming = 0;
    usb_audio_poll();
    usb_audio_ask(0);
    usb_audio_poll();
    CHECK_EQ(host_heap_blocks, 0);
}

static void test_no_room(void)
{
    struct usb_audio_info u;

    host_heap_largest = 1000;           /* the heap cut up: no 4 KB block */
    load(1);
    CHECK_EQ(drv_asked, 0);             /* OFF, said so */
    CHECK_EQ(host_heap_blocks, 0);
    usb_audio_get(&u);
    CHECK(!u.on && u.refused);
    usb_audio_sample(1);
    host_heap_largest = (size_t)-1;
    usb_audio_ask(1);                   /* asked again, with the room: ON */
    usb_audio_poll();
    usb_audio_get(&u);
    CHECK(u.on && !u.refused);
    CHECK_EQ(drv_asked, 1);
    usb_audio_ask(0);
    usb_audio_poll();
    CHECK_EQ(host_heap_blocks, 0);
    CHECK_EQ(host_heap_full, 0);        /* asked before taking: never the hook's case */
}

int main(void)
{
    test_saved_byte();
    test_off();
    test_on();
    test_switching();
    test_no_room();
    return check_done("test_usb_audio");
}
