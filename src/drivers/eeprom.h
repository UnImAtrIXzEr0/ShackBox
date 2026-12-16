/* The settings EEPROM, read only (eeprom.c) */
#ifndef EEPROM_H
#define EEPROM_H

#include <stdint.h>

#define EEPROM_SIZE 0x40000             /* the stock firmware's address space */

/* @n bytes from the stock firmware's address @addr; 0, or -1 if the chips
 * did not answer. One task at a time: it holds eeprom_lock() throughout. */
int eeprom_read(uint32_t addr, uint8_t *buf, int n);

/* APP.BIN: a mutex (rtos/locks.c); BOOT.BIN: nothing (eeprom.c) */
void eeprom_lock(void);
void eeprom_unlock(void);

#endif
