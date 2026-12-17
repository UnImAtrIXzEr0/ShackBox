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

/* the same with the CI-V port: release 1.01, so that a PC that keeps what
 * it learnt of a device by its release takes the new layout afresh */
static const uint8_t dev_desc_civ[18] = {
    18, 1, 0x00, 0x02,
    0xEF, 0x02, 0x01,
    64,
    0x09, 0x12, 0x01, 0x00,
    0x01, 0x01,                 /* device release 1.01 */
    1, 2, 0,
    1,
};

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

#define CFG_CIV_LEN (9 + 2 * 66)
static const uint8_t cfg_desc_civ[CFG_CIV_LEN] = {
    9, 2, CFG_CIV_LEN & 0xFF, CFG_CIV_LEN >> 8, 4, 1, 0, 0xC0, 50,
    ACM(0, 3, USB_EP_NOTE, USB_EP_OUT, USB_EP_IN),
    ACM(USB_CIV_IF, 4, USB_EP_NOTE2, USB_EP_OUT2, USB_EP_IN2),
};

static const char *const strings[] = {
    0, "IC-705 homebrew", "IC-705 SD boot", "ShackBox console", "ShackBox CI-V",
};

const uint8_t *usb_desc_device(int civ)
{
    return civ ? dev_desc_civ : dev_desc;
}

const uint8_t *usb_desc_config(int civ, int *len)
{
    *len = civ ? CFG_CIV_LEN : CFG_LEN;
    return civ ? cfg_desc_civ : cfg_desc;
}

const char *usb_desc_string(int civ, int i)
{
    int n = civ ? 5 : 3;                /* without the port, as before: 1 and 2 */

    return i > 0 && i < n ? strings[i] : 0;
}
