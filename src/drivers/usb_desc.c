/* The USB descriptors (usb_desc.h). */
#include "usb_desc.h"

static const uint8_t dev_desc[18] = {
    18, 1, 0x00, 0x02,          /* USB 2.0 */
    0xEF, 0x02, 0x01,           /* composite with an interface association */
    64,                         /* control packets */
    0x09, 0x12, 0x01, 0x00,     /* 1209:0001, the pid.codes test ID */
    0x00, 0x01,                 /* device release 1.00 */
    1, 2, 0,                    /* manufacturer, product, no serial number */
    1,
};

/* the others: release 1.01 (CI-V port), 1.02 (audio), 1.03 (both), so that
 * a PC that keeps what it learnt of a device by its release takes the new
 * layout afresh */
#define DEV(rel) { \
    18, 1, 0x00, 0x02, \
    0xEF, 0x02, 0x01, \
    64, \
    0x09, 0x12, 0x01, 0x00, \
    rel, 0x01,                  /* device release 1.0x */ \
    1, 2, 0, \
    1, \
}
static const uint8_t dev_desc_civ[18] = DEV(0x01);
static const uint8_t dev_desc_audio[18] = DEV(0x02);
static const uint8_t dev_desc_both[18] = DEV(0x03);

#define CFG_LEN 75
static const uint8_t cfg_desc[CFG_LEN] = {
    9, 2, CFG_LEN, 0, 2, 1, 0, 0xC0, 50,    /* self powered, 100 mA */
    8, 11, 0, 2, 2, 2, 1, 0,                /* interfaces 0-1: CDC-ACM */
    9, 4, 0, 0, 1, 2, 2, 1, 0,              /* interface 0: communication */
    5, 0x24, 0x00, 0x10, 0x01,              /* header, CDC 1.10 */
    5, 0x24, 0x01, 0x00, 1,                 /* call management */
    4, 0x24, 0x02, 0x02,                    /* ACM: line coding, line state */
    5, 0x24, 0x06, 0, 1,                    /* union: 0 controls 1 */
    7, 5, USB_EP_NOTE, 3, 8, 0, 16,         /* notifications, 16 ms */
    9, 4, 1, 0, 2, 0x0A, 0, 0, 0,           /* interface 1: data */
    7, 5, USB_EP_OUT, 2, USB_MAXP, 0, 0,
    7, 5, USB_EP_IN, 2, USB_MAXP, 0, 0,
};

/* one CDC-ACM function: interfaces @c (communication) and @c + 1 (data),
 * named by string @s */
#define ACM(c, s, note, out, in) \
    8, 11, c, 2, 2, 2, 1, s,                /* IAD: interfaces c, c+1 */ \
    9, 4, c, 0, 1, 2, 2, 1, s,              /* communication */ \
    5, 0x24, 0x00, 0x10, 0x01,              /* header, CDC 1.10 */ \
    5, 0x24, 0x01, 0x00, c + 1,             /* call management: data on c+1 */ \
    4, 0x24, 0x02, 0x02,                    /* ACM: line coding, line state */ \
    5, 0x24, 0x06, c, c + 1,                /* union: c controls c+1 */ \
    7, 5, note, 3, 8, 0, 16,                /* notifications, 16 ms */ \
    9, 4, c + 1, 0, 2, 0x0A, 0, 0, 0,       /* data */ \
    7, 5, out, 2, USB_MAXP, 0, 0, \
    7, 5, in, 2, USB_MAXP, 0, 0

/* A USB Audio 1.0 function, the receive audio to the PC (USB Device Class
 * Definition for Audio Devices 1.0, 1998, and its Audio Data Formats and
 * Terminal Types 1.0: section numbers below; docs/PROVENANCE.md): the
 * association, the audio control interface @c with an input terminal (the
 * receiver's audio: "microphone" to the PC, what it knows as a recording
 * source) wired to an output terminal (USB streaming: to the PC), and the
 * audio streaming interface @c + 1: alternate setting 0 without an
 * endpoint (not streaming), 1 with the isochronous IN endpoint, 16 kHz
 * 16-bit mono PCM. The only endpoint is IN: the PC cannot send audio to
 * the radio (tools/test_tx_paths.py, tests/test_usb_desc.c). Named by
 * string @s. 99 bytes. */
#define UAC_AC_LEN (9 + 12 + 9)         /* the class-specific AC descriptors */
#define UAC_IT_ID 1                     /* the input terminal */
#define UAC_OT_ID 2                     /* the output terminal */
#define UAC_FUNC(c, s, ep) \
    8, 11, c, 2, 1, 1, 0, s,            /* IAD: interfaces c, c+1, audio */ \
    9, 4, c, 0, 0, 1, 1, 0, s,          /* 4.3.1 audio control, no endpoint */ \
    9, 0x24, 1, 0x00, 0x01,             /* 4.3.2 header, ADC 1.00 */ \
        UAC_AC_LEN, 0, 1, c + 1,        /*   its length, one streaming interface: c+1 */ \
    12, 0x24, 2, UAC_IT_ID,             /* 4.3.2.1 input terminal */ \
        0x01, 0x02, 0,                  /*   microphone (0201), no associated terminal */ \
        1, 0x00, 0x00, 0, 0,            /*   one channel, no spatial position, no names */ \
    9, 0x24, 3, UAC_OT_ID,              /* 4.3.2.2 output terminal */ \
        0x01, 0x01, 0, UAC_IT_ID, 0,    /*   USB streaming (0101), from the input terminal */ \
    9, 4, c + 1, 0, 0, 1, 2, 0, 0,      /* 4.5.1 audio streaming, alt 0: idle */ \
    9, 4, c + 1, 1, 1, 1, 2, 0, 0,      /*   alt 1: one endpoint */ \
    7, 0x24, 1, UAC_OT_ID, 1, 0x01, 0x00,   /* 4.5.2 general: to the output terminal, PCM */ \
    11, 0x24, 2, 1, 1, 2, 16, 1,        /* format type I: mono, 2 bytes, 16 bits, one rate */ \
        USB_AUDIO_RATE & 0xFF, (USB_AUDIO_RATE >> 8) & 0xFF, USB_AUDIO_RATE >> 16, \
    9, 5, ep, 0x05,                     /* 4.6.1.1 isochronous, asynchronous */ \
        USB_AUDIO_MAXP, 0, 1, 0, 0,     /*   34 bytes, every frame */ \
    7, 0x25, 1, 0x00, 0, 0, 0           /* 4.6.1.2 general: no controls */
#define UAC_FUNC_LEN 99

#define CFG_CIV_LEN (9 + 2 * 66)
static const uint8_t cfg_desc_civ[CFG_CIV_LEN] = {
    9, 2, CFG_CIV_LEN & 0xFF, CFG_CIV_LEN >> 8, 4, 1, 0, 0xC0, 50,
    ACM(0, 3, USB_EP_NOTE, USB_EP_OUT, USB_EP_IN),
    ACM(USB_CIV_IF, 4, USB_EP_NOTE2, USB_EP_OUT2, USB_EP_IN2),
};

#define CFG_AUDIO_LEN (9 + 66 + UAC_FUNC_LEN)
static const uint8_t cfg_desc_audio[CFG_AUDIO_LEN] = {
    9, 2, CFG_AUDIO_LEN & 0xFF, CFG_AUDIO_LEN >> 8, 4, 1, 0, 0xC0, 50,
    ACM(0, 3, USB_EP_NOTE, USB_EP_OUT, USB_EP_IN),
    UAC_FUNC(2, 5, USB_EP_AUDIO),
};

#define CFG_BOTH_LEN (9 + 2 * 66 + UAC_FUNC_LEN)
static const uint8_t cfg_desc_both[CFG_BOTH_LEN] = {
    9, 2, CFG_BOTH_LEN & 0xFF, CFG_BOTH_LEN >> 8, 6, 1, 0, 0xC0, 50,
    ACM(0, 3, USB_EP_NOTE, USB_EP_OUT, USB_EP_IN),
    ACM(USB_CIV_IF, 4, USB_EP_NOTE2, USB_EP_OUT2, USB_EP_IN2),
    UAC_FUNC(4, 5, USB_EP_AUDIO),
};

static const char *const strings[] = {
    0, "IC-705 homebrew", "IC-705 SD boot", "ShackBox console", "ShackBox CI-V", "ShackBox RX audio",
};

const uint8_t *usb_desc_device(int flags)
{
    switch (flags & 3) {
    case USB_DESC_CIV:
        return dev_desc_civ;
    case USB_DESC_AUDIO:
        return dev_desc_audio;
    case USB_DESC_CIV | USB_DESC_AUDIO:
        return dev_desc_both;
    }
    return dev_desc;
}

const uint8_t *usb_desc_config(int flags, int *len)
{
    switch (flags & 3) {
    case USB_DESC_CIV:
        *len = CFG_CIV_LEN;
        return cfg_desc_civ;
    case USB_DESC_AUDIO:
        *len = CFG_AUDIO_LEN;
        return cfg_desc_audio;
    case USB_DESC_CIV | USB_DESC_AUDIO:
        *len = CFG_BOTH_LEN;
        return cfg_desc_both;
    }
    *len = CFG_LEN;
    return cfg_desc;
}

/* 1, 2 always (as before); 3 the console's name with either function; 4
 * the CI-V port's, 5 the audio's, with theirs */
const char *usb_desc_string(int flags, int i)
{
    switch (i) {
    case 1:
    case 2:
        return strings[i];
    case 3:
        return flags & 3 ? strings[3] : 0;
    case 4:
        return flags & USB_DESC_CIV ? strings[4] : 0;
    case 5:
        return flags & USB_DESC_AUDIO ? strings[5] : 0;
    }
    return 0;
}
