/* A USB serial port (CDC-ACM) on the IC-705's USB socket, polled.
 *
 * usb_init() once, then usb_poll() often (every millisecond or so): it
 * follows the cable, answers the host and moves the data. Nothing here
 * uses interrupts or DMA. */
#ifndef USB_H
#define USB_H

#include <stdint.h>

enum usb_state {
    USB_NO_CABLE,       /* P3_9 high: no cable; the hub is off */
    USB_HUB,            /* the hub has power; waiting for it to power USB0 */
    USB_ATTACHED,       /* VBUS0 on, D+ pulled up; the host is setting us up */
    USB_CONFIGURED,     /* configured; no terminal program has the port open */
    USB_OPEN,           /* a terminal program has the port open (DTR) */
};

struct usb_stats {
    uint32_t rx, tx;            /* bytes received, sent */
    uint32_t resets, setups;    /* bus resets, control requests */
    uint8_t address;
    uint16_t timeouts;          /* control data stages the host did not finish */
    uint32_t civ_rx, civ_tx;    /* the CI-V port's bytes received, sent */
};

void usb_init(void);
void usb_poll(void);
enum usb_state usb_state(void);
const char *usb_state_name(enum usb_state s);
const struct usb_stats *usb_stats(void);

/* Bytes from the host; returns how many were copied (0: none waiting). */
int usb_read(uint8_t *buf, int max);
/* Queue bytes for the host; returns how many fitted. Dropped while the port
 * is not configured. */
int usb_write(const void *buf, int n);
void usb_puts(const char *s);
void usb_flush(uint32_t ms);             /* until the queue has gone, at most @ms */
void usb_stop(void);                    /* detach, hub off, USB0 stopped */

/* The CI-V port (docs/CIV.md): a second serial port next to the console,
 * for PC programs that speak Icom's CI-V. Asked for (1) or not (0, the
 * power-on state, and BOOT.BIN's) before usb_init(): the host sees the
 * layout usb_init() starts with, so a change means usb_stop(), this,
 * usb_init(). The console is the same either way. */
void usb_civ_enable(int on);
int usb_civ_on(void);                   /* 1: running with the port */
int usb_civ_ready(void);                /* 1: and the host has set it up */
/* its bytes from the PC; 0: none waiting */
int usb_civ_read(uint8_t *buf, int max);
/* @n bytes to the PC, all (n) or none (0): no room, or not set up. DTR and
 * RTS on it are only noted: they key nothing. */
int usb_civ_write(const void *buf, int n);

#endif
