/* The CI-V port on the USB cable (docs/CIV.md): SET > Function > CI-V USB
 * and CI-V Address, and the bytes between drivers/usb.c's second serial
 * port and the protocol (civ.h).
 *
 *   civ_usb_load   the remote task, before usb_init(): the port as saved
 *                  (OFF unless it says exactly ON)
 *   civ_usb_ask    any task (the menu): turn it ON or OFF now. The remote
 *                  task takes it between transfers: the USB cable is
 *                  detached and attached again (the console goes for a
 *                  moment), as the PC must see the new layout
 *   civ_usb_addr   any task (the menu): the address answered to
 *   civ_usb_poll   the remote task, between transfers (card_poll)
 *
 * It reads the settings, never writes them: the menu does. Nothing here
 * keys or changes the transmit switch, the power cap or the band limits
 * (tools/test_tx_paths.py). */
#ifndef CIV_USB_H
#define CIV_USB_H

#include <stdint.h>
#include "settings.h"

#define CIV_USB_ON 1                    /* the saved byte that means ON */

/* the saved byte as the switch: 1 only for CIV_USB_ON */
int civ_usb_on_of(int saved);
void civ_usb_load(const struct settings *s);
void civ_usb_ask(int on);
void civ_usb_addr(uint8_t addr);
void civ_usb_poll(void);
/* for "info" and the console: ON/OFF now, the address, frames, NG sent */
int civ_usb_state(uint8_t *addr, uint32_t *frames, uint32_t *ng);

#endif
