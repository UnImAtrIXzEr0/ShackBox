/* SET > Function > Auto Power OFF (apo.c), as stock's: the radio switches
 * itself off after this long with no key, dial or touch (the console's
 * "ui" inputs count too), never while transmitting. The power-off is the
 * POWER key's (app_switch_off: the settings saved, the modules stopped).
 *
 * The logic alone, the same on the radio and in the tests; main.c follows
 * the inputs and asks for the power-off. */
#ifndef APO_H
#define APO_H

#include <stdint.h>

/* minutes: 0 OFF, 30, 60, 90 or 120; any task writes it, the gui task follows */
extern volatile int apo_min;

int apo_ok(int min);                    /* 1: one of the values above */
int apo_next(int min);                  /* OFF -> 30 -> 60 -> 90 -> 120 -> OFF */
/* the settings' byte (settings.h apo_min) into apo_min, anything not valid OFF */
void apo_load(uint8_t code);
/* 1: time to switch off, with @min, the last input at @last and now @now (ms) */
int apo_due(int min, uint32_t last, uint32_t now);

#endif
