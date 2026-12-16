/* eebackup.c: on start, a copy of the radio's two EEPROMs (this radio's
 * calibration and settings) on the SD card, made once, never overwritten. */
#ifndef EEBACKUP_H
#define EEBACKUP_H

/* From the remote task's card poll (remote_task_poll's function): the
 * first call with the card open does the work; later calls do nothing.
 * 0: the copy is on the card (made now or before), or an E_ code. */
int eebackup_poll(void);

#endif
