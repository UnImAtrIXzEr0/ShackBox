/* The USB descriptors (usb.c), apart so that the host tests can check them
 * (tests/test_usb_desc.c). Four configurations of the same device, chosen
 * by USB_DESC_* flags:
 *
 *   0      one CDC-ACM function, interfaces 0-1: the console. The bytes
 *          the firmware has always sent (bcdDevice 1.00).
 *   CIV    two, each behind an interface association (IAD): interfaces
 *          0-1 the console as before (EP 83 notify, 01 out, 82 in), 2-3
 *          the CI-V port (EP 86 notify, 04 out, 85 in); bcdDevice 1.01 and
 *          names for the two ("ShackBox console", "ShackBox CI-V"), so
 *          that the PC tells them apart. docs/CIV.md.
 *   AUDIO  the console (as with CIV), then a USB Audio 1.0 function behind
 *          its IAD: interfaces 2 (audio control) and 3 (audio streaming),
 *          the receive audio to the PC, 16 kHz 16-bit mono, on one
 *          isochronous IN endpoint (87). Nothing from the PC: no OUT
 *          streaming endpoint at all. bcdDevice 1.02. docs/USB_AUDIO.md.
 *   CIV | AUDIO  the console, the CI-V port (2-3), the audio (4-5);
 *          bcdDevice 1.03.
 * Every interface keeps its number whatever else is there but the audio's
 * (after the CI-V port's, when that is on). */
#ifndef USB_DESC_H
#define USB_DESC_H

#include <stdint.h>

#define USB_EP_OUT    0x01              /* the console's */
#define USB_EP_IN     0x82
#define USB_EP_NOTE   0x83
#define USB_EP_OUT2   0x04              /* the CI-V port's */
#define USB_EP_IN2    0x85
#define USB_EP_NOTE2  0x86
#define USB_MAXP      64
#define USB_CIV_IF    2                 /* the CI-V port's communication interface */
#define USB_EP_AUDIO  0x87              /* the receive audio: isochronous IN */
#define USB_AUDIO_MAXP 34               /* 17 samples of 16 bits (uac_rate.h UAC_MAX_BYTES) */
#define USB_AUDIO_RATE 16000            /* samples a second, the only rate */

#define USB_DESC_CIV   1                /* the CI-V port */
#define USB_DESC_AUDIO 2                /* the receive audio */

/* the audio function's interfaces: control, then streaming (+1) */
static inline int usb_audio_if(int flags)
{
    return flags & USB_DESC_CIV ? 4 : 2;
}

const uint8_t *usb_desc_device(int flags);          /* 18 bytes */
const uint8_t *usb_desc_config(int flags, int *len);
/* string descriptor @i's text (1..); 0 when there is none */
const char *usb_desc_string(int flags, int i);

#endif
