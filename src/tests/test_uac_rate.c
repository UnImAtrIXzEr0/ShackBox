/* app/uac_rate.c: USB audio's sample packer and rate adapter
 * (docs/USB_AUDIO.md). The exact packet sizes, frame by frame: nothing
 * until the ring has the target, then 16 samples a frame at exactly 16
 * kHz; 15..17 while the DSP's clock and the PC's drift apart (to +-1 %),
 * the feed coming in 10 ms bursts and the PC missing frames, with every
 * sample delivered in order and none dropped; the feed stopping (what
 * there is, then empty packets, then priming again); the PC not taking
 * (the new samples dropped, never waited for, then the backlog cut to the
 * target at once); the packet's room respected; no buffer: nothing. */
#include "host.h"
#include "../app/uac_rate.c"

static int16_t ring_buf[UAC_RING];
static struct uac_ring r;

/* the samples put are a count; what comes out is checked against it */
static uint16_t next_in, next_out;
static uint32_t out_of_order;

static void put_n(int n)
{
    for (int i = 0; i < n; i++)
        uac_put(&r, (int16_t)next_in++);
}

/* one frame's packet: its samples, checked in order */
static int frame(void)
{
    uint8_t p[UAC_MAX_BYTES];
    int b = uac_packet(&r, p, sizeof p);

    for (int i = 0; i + 1 < b; i += 2) {
        uint16_t s = (uint16_t)(p[i] | p[i + 1] << 8);

        if (s != next_out)
            out_of_order++;
        next_out = (uint16_t)(s + 1);
    }
    return b;
}

static void fresh(void)
{
    uac_init(&r, ring_buf);
    next_in = next_out = 0;
    out_of_order = 0;
}

static void test_constants(void)
{
    CHECK_EQ(UAC_NOMINAL, 16);
    CHECK_EQ(UAC_MAX_BYTES, 34);
    CHECK_EQ(UAC_RING & (UAC_RING - 1), 0);
    /* a 10 ms burst (160) and a late radio task above the target; the
     * stall cut below the ring's end */
    CHECK(UAC_TARGET >= 2 * 160);
    CHECK(UAC_TARGET < UAC_DROP_ABOVE && UAC_DROP_ABOVE < UAC_RING);
    CHECK(UAC_DROP_ABOVE - UAC_TARGET >= 1000);
}

/* nothing until the target is there; then 16 a frame, exactly */
static void test_exact(void)
{
    int bad = 0;

    fresh();
    put_n(UAC_TARGET - 1);
    for (int i = 0; i < 5; i++)
        CHECK_EQ(frame(), 0);          /* still filling */
    CHECK_EQ(r.tail, 0);
    put_n(1);
    CHECK_EQ(frame(), 32);
    for (int f = 0; f < 60000; f++) {   /* a minute, the feed sample-exact */
        put_n(16);
        if (frame() != 32)
            bad++;
    }
    CHECK_EQ(bad, 0);
    CHECK_EQ(r.head - r.tail, UAC_TARGET - 16);
    CHECK_EQ(out_of_order, 0);
    CHECK_EQ(r.full_drops + r.stall_drops + r.underruns, 0);
    CHECK_EQ(r.packets, 60001);
    CHECK_EQ(r.samples, 60001u * 16);
}

/* @ppm: the DSP's clock against the PC's; the feed in bursts every
 * @period_ms (+ up to @jitter_ms); the PC missing one frame in @miss (0
 * none). @seconds simulated. */
struct run {
    int sizes[UAC_MAX + 1];             /* packets of each size, after priming */
    uint32_t fill_lo, fill_hi;          /* after the first two seconds */
    uint32_t in, out;
};

static void run(int ppm, int period_ms, int jitter_ms, int miss, int seconds, struct run *o)
{
    uint64_t made = 0;                  /* samples x 1e6, owed by the feed */
    uint32_t seed = 12345;
    int next_burst = 0, primed_once = 0;

    fresh();
    for (int i = 0; i <= UAC_MAX; i++)
        o->sizes[i] = 0;
    o->fill_lo = ~0u;
    o->fill_hi = 0;
    for (int ms = 0; ms < seconds * 1000; ms++) {
        int b;

        made += (uint64_t)(1000000 + ppm) * 16;
        if (ms >= next_burst) {         /* the radio task: all it owes */
            int n = (int)(made / 1000000);

            made -= (uint64_t)n * 1000000;
            put_n(n);
            seed = seed * 1103515245u + 12345u;
            next_burst = ms + period_ms + (jitter_ms ? (int)((seed >> 16) % (unsigned)(jitter_ms + 1)) : 0);
        }
        if (miss && ms % miss == miss - 1)
            continue;                   /* the remote task late: the PC got an empty packet */
        b = frame();
        if (r.primed)
            primed_once = 1;
        if (primed_once)
            o->sizes[b / 2 <= UAC_MAX ? b / 2 : 0]++;
        if (ms >= 2000) {
            uint32_t fill = r.head - r.tail;

            if (fill < o->fill_lo)
                o->fill_lo = fill;
            if (fill > o->fill_hi)
                o->fill_hi = fill;
        }
    }
    o->in = r.head;
    o->out = r.samples;
}

static void test_drift(void)
{
    static const int ppms[] = { 0, 100, -100, 1000, -1000, 10000, -10000 };
    static const int miss[] = { 0, 0, 0, 0, 0, 50, 0 };
    struct run o;

    for (unsigned k = 0; k < sizeof ppms / sizeof ppms[0]; k++) {
        run(ppms[k], 10, 3, miss[k], 120, &o);
        /* only 15, 16 and 17 once running: never an empty packet or a short one */
        for (int i = 0; i <= UAC_MAX; i++)
            if (i < 15)
                CHECK_EQ(o.sizes[i], 0);
        CHECK(o.sizes[16] > 0);
        CHECK_EQ(out_of_order, 0);
        CHECK_EQ(r.full_drops + r.stall_drops + r.underruns, 0);
        /* everything put came out, but what the ring holds */
        CHECK_EQ(o.in - o.out, r.head - r.tail);
        /* the ring stays round the target: a burst's swing, never dry */
        CHECK(o.fill_lo > 16);
        CHECK(o.fill_hi < UAC_DROP_ABOVE / 2);
        if (ppms[k] == 0 && !miss[k])   /* matched clocks: almost all 16 */
            CHECK(o.sizes[15] + o.sizes[17] < o.sizes[16] / 20);
    }
    /* the PC missing one frame in 20 (5 %) on top of -1 %: still kept up */
    run(-10000, 10, 3, 20, 120, &o);
    CHECK_EQ(out_of_order, 0);
    CHECK_EQ(r.full_drops + r.stall_drops + r.underruns, 0);
    CHECK(o.fill_hi < UAC_DROP_ABOVE / 2);
}

/* the feed stops: what there is, then nothing; back: primed again */
static void test_underrun(void)
{
    int b, frames = 0;

    fresh();
    put_n(UAC_TARGET);
    CHECK_EQ(frame(), 32);
    for (int f = 0; f < 100; f++) {
        put_n(16);
        CHECK_EQ(frame(), 32);
    }
    /* stopped: the ring empties 15..17 a frame, the last packet what was
     * left, then empty ones */
    {
        int got = 0, short_ones = 0;

        for (int f = 0; f < 100 && (b = frame()) > 0; f++) {
            frames++;
            got += b / 2;
            if (b < 30)
                short_ones++;
        }
        CHECK_EQ(got, UAC_TARGET - 16);
        CHECK(short_ones <= 1);
        CHECK(frames >= (UAC_TARGET - 16) / 17 && frames <= (UAC_TARGET - 16) / 15 + 1);
    }
    CHECK_EQ(r.underruns, 1);
    CHECK_EQ(r.primed, 0);
    CHECK_EQ(r.head, r.tail);
    for (int f = 0; f < 10; f++)
        CHECK_EQ(frame(), 0);
    CHECK_EQ(r.underruns, 1);           /* counted once */
    put_n(UAC_TARGET / 2);              /* back, not yet the target: still empty */
    CHECK_EQ(frame(), 0);
    put_n(UAC_TARGET / 2);
    CHECK_EQ(frame(), 32);
    CHECK_EQ(out_of_order, 0);
}

/* the PC stops taking: new samples dropped at the ring's end, never
 * waited for; when it takes again, the backlog goes at once, down to the
 * target, the newest kept */
static void test_overrun(void)
{
    int16_t want;
    uint8_t p[UAC_MAX_BYTES];

    fresh();
    put_n(UAC_TARGET);
    CHECK_EQ(frame(), 32);
    put_n(UAC_RING + 500);              /* the PC gone for 160 ms */
    CHECK_EQ(r.head - r.tail, UAC_RING);
    CHECK_EQ(r.full_drops, UAC_TARGET - 16 + 500);
    want = (int16_t)(r.head - UAC_TARGET);  /* the oldest the cut keeps */
    CHECK_EQ(uac_packet(&r, p, sizeof p), 32);
    CHECK_EQ((int16_t)(p[0] | p[1] << 8), want);
    CHECK_EQ(r.stall_drops, UAC_RING - UAC_TARGET);
    CHECK_EQ(r.head - r.tail, UAC_TARGET - 16);
    CHECK_EQ(r.underruns, 0);
    for (int f = 0; f < 1000; f++) {    /* and on as before */
        put_n(16);
        CHECK(uac_packet(&r, p, sizeof p) >= 30);
    }
    CHECK_EQ(r.stall_drops, UAC_RING - UAC_TARGET);
}

static void test_edges(void)
{
    uint8_t p[UAC_MAX_BYTES];

    fresh();
    put_n(UAC_TARGET + 100);
    CHECK_EQ(uac_packet(&r, p, 10), 10);    /* the room given: 5 samples */
    CHECK_EQ(uac_packet(&r, p, 1), 0);
    CHECK_EQ(uac_packet(&r, p, 0), 0);
    uac_restart(&r);                    /* the PC started the stream: from now */
    CHECK_EQ(r.head, r.tail);
    CHECK_EQ(r.primed, 0);
    CHECK_EQ(uac_packet(&r, p, sizeof p), 0);

    uac_init(&r, 0);                    /* no buffer (OFF): nothing, no harm */
    uac_put(&r, 1);
    CHECK_EQ(r.head, 0);
    CHECK_EQ(uac_packet(&r, p, sizeof p), 0);
    CHECK_EQ(r.full_drops, 0);
}

int main(void)
{
    test_constants();
    test_exact();
    test_drift();
    test_underrun();
    test_overrun();
    test_edges();
    return check_done("test_uac_rate");
}
