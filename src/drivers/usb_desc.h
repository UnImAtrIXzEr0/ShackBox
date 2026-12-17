/* The USB descriptors (usb.c), apart so that the host tests can check them
 * (tests/test_usb_desc.c). Two configurations of the same device:
 *
 *   civ 0  one CDC-ACM function, interfaces 0-1: the console. The bytes
 *          the firmware has always sent (bcdDevice 1.00).
 *   civ 1  two, each behind an interface association (IAD): interfaces
 *          0-1 the console as before (EP 83 notify, 01 out, 82 in), 2-3
 *          the CI-V port (EP 86 notify, 04 out, 85 in); bcdDevice 1.01 and
 *          names for the two ("ShackBox console", "ShackBox CI-V"), so
 *          that the PC tells them apart. docs/CIV.md. */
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

const uint8_t *usb_desc_device(int civ);            /* 18 bytes */
const uint8_t *usb_desc_config(int civ, int *len);
/* string descriptor @i's text (1..); 0 when there is none */
const char *usb_desc_string(int civ, int i);

#endif
