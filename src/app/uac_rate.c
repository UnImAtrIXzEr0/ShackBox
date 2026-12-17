/* USB audio's sample packer and rate adapter: see uac_rate.h */
#include "uac_rate.h"

/* the compiler keeps the sample and its count in order (one core: no more
 * is needed between the two tasks) */
#define ORDER() __asm__ volatile("" ::: "memory")

void uac_init(struct uac_ring *r, int16_t *buf)
{
    r->buf = buf;
    r->head = r->tail = 0;
    r->primed = 0;
    r->avg = 0;
    r->phase = 0;
    r->full_drops = r->stall_drops = r->underruns = 0;
    r->packets = r->samples = 0;
}

void uac_put(struct uac_ring *r, int16_t s)
{
    uint32_t h = r->head;

    if (!r->buf)
        return;
    if (h - r->tail >= UAC_RING) {      /* the PC is behind: drop, never wait */
        r->full_drops++;
        return;
    }
    r->buf[h & (UAC_RING - 1)] = s;
    ORDER();
    r->head = h + 1;                    /* the sample is there before the count says so */
}

void uac_restart(struct uac_ring *r)
{
    r->tail = r->head;
    r->primed = 0;
    r->phase = 0;
}

int uac_packet(struct uac_ring *r, uint8_t *out, int max)
{
    uint32_t t = r->tail, fill = r->head - t;
    int32_t err, step;
    int n;

    if (!r->buf || max < 2)
        return 0;
    ORDER();                            /* the samples read after the count */
    if (!r->primed) {
        if (fill < UAC_TARGET)
            return 0;                   /* still filling: an empty packet */
        r->primed = 1;
        r->avg = (int32_t)fill * 16;
        r->phase = 0;
    }
    if (fill > UAC_DROP_ABOVE) {        /* a long stall: the oldest go */
        r->stall_drops += fill - UAC_TARGET;
        t += fill - UAC_TARGET;
        fill = UAC_TARGET;
        r->avg = (int32_t)fill * 16;
    }
    r->avg += ((int32_t)fill * 16 - r->avg) >> UAC_AVG_SHIFT;
    err = (r->avg >> 4) - UAC_TARGET;   /* samples too many (+) or too few (-) */
    step = err * UAC_GAIN;
    if (step > 65536)
        step = 65536;
    if (step < -65536)
        step = -65536;
    r->phase += (uint32_t)((UAC_NOMINAL << 16) + step);
    n = (int)(r->phase >> 16);
    r->phase &= 0xFFFF;
    if (n > UAC_MAX)
        n = UAC_MAX;
    if (n > max / 2)
        n = max / 2;
    if ((uint32_t)n > fill) {           /* ran dry: what there is, then prime again */
        n = (int)fill;
        r->primed = 0;
        r->underruns++;
    }
    for (int i = 0; i < n; i++) {
        uint16_t s = (uint16_t)r->buf[(t + i) & (UAC_RING - 1)];

        out[2 * i] = (uint8_t)s;
        out[2 * i + 1] = (uint8_t)(s >> 8);
    }
    r->tail = t + n;
    if (n) {
        r->packets++;
        r->samples += n;
    }
    return 2 * n;
}
