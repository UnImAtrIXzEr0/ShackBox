/* USB audio (docs/USB_AUDIO.md): SET > Function > USB Audio, the receive
 * audio to the PC as a USB sound card's input (WSJT-X, fldigi), and the
 * samples between main.c's audio_sample (the DSP's 16 kHz feed) and
 * drivers/usb.c's isochronous endpoint, through uac_rate.h.
 *
 *   usb_audio_load    the remote task, before usb_init(): as saved (OFF
 *                     unless it says exactly ON); its ring (4 KB) from
 *                     the heap only while ON
 *   usb_audio_ask     any task (the menu): ON or OFF now. The remote task
 *                     takes it between transfers: the USB cable is
 *                     detached and attached again (the console goes for a
 *                     moment), as the PC must see the new layout
 *   usb_audio_poll    the remote task, between transfers (card_poll): the
 *                     DSP's feed asked for (RADIO_AUDIO_USB) while the PC
 *                     has the stream open, and only then
 *   usb_audio_sample  the radio task: one sample of the feed; never waits
 *
 * Receive only: the radio's audio to the PC, never the other way. There
 * is no audio OUT endpoint (usb_desc.c), and nothing here names a
 * transmit entry point (tools/test_tx_paths.py). It reads the settings,
 * never writes them: the menu does. */
#ifndef USB_AUDIO_H
#define USB_AUDIO_H

#include <stdint.h>
#include "settings.h"

#define USB_AUDIO_ON 1                  /* the saved byte that means ON */

/* the saved byte as the switch: 1 only for USB_AUDIO_ON */
int usb_audio_on_of(int saved);
void usb_audio_load(const struct settings *s);
void usb_audio_ask(int on);
void usb_audio_poll(void);
void usb_audio_sample(int16_t s);

/* for "info" and SET > Connectors */
struct usb_audio_info {
    int on;                             /* running with the audio function */
    int refused;                        /* ON asked, no room for the ring: OFF */
    int streaming;                      /* the PC has the stream open */
    uint32_t packets, samples;          /* to the PC */
    uint32_t full_drops, stall_drops, underruns;   /* uac_rate.h */
};
void usb_audio_get(struct usb_audio_info *i);

#endif
