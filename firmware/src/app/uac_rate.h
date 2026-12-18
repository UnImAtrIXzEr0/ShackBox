/* USB audio's sample packer and rate adapter (docs/USB_AUDIO.md): the
 * receive audio's 16 kHz samples, as the DSP's feed delivers them (main.c
 * audio_sample, a burst every 10 ms or so, the radio task), into one
 * isochronous packet per USB frame (1 ms) for the PC (drivers/usb.c, the
 * remote task).
 *
 * The two clocks are not the same: the DSP's 16 kHz and the PC's 1 ms
 * frames drift apart, and frames are missed when the remote task is late.
 * The endpoint is asynchronous (USB Audio 1.0, 3.7.2.2: the device's own
 * clock; the host takes what each packet holds), so the rate is matched
 * here by the packets' size: 16 samples, now and then 15 or 17, from how
 * full the ring is, averaged over the bursts. A proportional controller on
 * that average, through a phase accumulator, so that the sizes stay 15..17
 * and the long-run count is the producer's exactly.
 *
 * Nothing waits:
 *   - the ring full (the PC not taking it): the new sample is dropped
 *     (uac_put), counted;
 *   - far too full (a long stall): the oldest go at once, down to the
 *     target (uac_packet), counted;
 *   - empty (the feed stopped): the packet holds what there is, then the
 *     packets are empty until the ring has the target again (priming),
 *     counted as an underrun.
 *
 * One producer (uac_put) and one consumer (uac_packet, uac_restart), each
 * in its own task: head is the producer's, tail the consumer's. The buffer
 * is the caller's (heap, while the feature is ON). Host-tested
 * (tests/test_uac_rate.c). */
#ifndef UAC_RATE_H
#define UAC_RATE_H

#include <stdint.h>

#define UAC_RATE       16000            /* samples a second: the DSP's feed */
#define UAC_NOMINAL    (UAC_RATE / 1000)    /* samples a frame: 16 */
#define UAC_MAX        (UAC_NOMINAL + 1)    /* a packet at most: 17 samples */
#define UAC_MAX_BYTES  (2 * UAC_MAX)        /* 34: the endpoint's wMaxPacketSize */
#define UAC_RING       2048             /* samples (4 KB), a power of two: 128 ms */
#define UAC_TARGET     320              /* the fill kept, on average: 20 ms */
#define UAC_DROP_ABOVE 1536             /* more than this (96 ms): down to the target at once */
#define UAC_AVG_SHIFT  7                /* the fill averaged over about 128 frames */
/* the step per sample of error, in 1/65536 samples a frame: 256 samples
 * off the target, one sample a frame (the most); 256 frames to close the
 * gap against the average's 128: damped, no overshoot to speak of */
#define UAC_GAIN       256

struct uac_ring {
    int16_t *buf;                       /* UAC_RING samples; 0: none */
    volatile uint32_t head;             /* the producer's: samples put */
    volatile uint32_t tail;             /* the consumer's: samples taken or dropped */
    int primed;                         /* 0: filling to the target, packets empty */
    int32_t avg;                        /* the fill averaged, x16 */
    uint32_t phase;                     /* fractional samples, x65536 */
    uint32_t full_drops;                /* the producer's: samples dropped, ring full */
    uint32_t stall_drops;               /* the consumer's: samples dropped, far too full */
    uint32_t underruns;                 /* the ring ran dry */
    uint32_t packets, samples;          /* packets with samples, their samples */
};

/* @buf: UAC_RING samples (or 0) */
void uac_init(struct uac_ring *r, int16_t *buf);
/* the producer: one sample, never waits (dropped when the ring is full) */
void uac_put(struct uac_ring *r, int16_t s);
/* the consumer, once per frame the PC takes: the next packet into @out
 * (16-bit little-endian, mono), at most @max bytes; its length, 0 for an
 * empty packet */
int uac_packet(struct uac_ring *r, uint8_t *out, int max);
/* the consumer: what the ring holds dropped, priming again (the PC has
 * started the stream) */
void uac_restart(struct uac_ring *r);

#endif
