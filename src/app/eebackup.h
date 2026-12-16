/* eebackup.c: a copy of the radio's two EEPROMs (this radio's calibration
 * and settings) on the SD card, made once, never overwritten; a dated copy
 * of a chip that changed, at most once a week. Read only. */
#ifndef EEBACKUP_H
#define EEBACKUP_H

/* From the remote task's card poll (remote_task_poll's function), with the
 * card open. The work is done a slice at a time (EEBACKUP_SLICE_MS, then
 * as long again left to the other tasks), so it spreads over many calls:
 * 1 while at work, 0 when there is nothing (more) to do this boot, or an
 * E_ code when this call ended a part of it in failure. */
int eebackup_poll(void);

/* Set while the radio starts (main.c): no EEPROM reading until it is
 * cleared, or EEBACKUP_HOLD_MS after the start at the latest. */
extern volatile int eebackup_hold;

/* "info": one line, how far it got this boot (the remote task) */
void eebackup_info(void);

#define EEBACKUP_SLICE_MS 10
#define EEBACKUP_HOLD_MS  60000

#endif
