/* Locks the drivers ask for, under FreeRTOS. Without these (BOOT.BIN, one
 * task) the drivers' own weak versions do nothing. */
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"
#include "sublink.h"
#include "eeprom.h"

/* The sub-CPU link (sublink.c): a recursive mutex, made at its first use.
 * Before the scheduler runs there is one thread, and nothing to lock. */
static SemaphoreHandle_t sublink_mutex;

void sublink_lock(void)
{
    if (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING)
        return;
    if (!sublink_mutex) {
        vTaskSuspendAll();              /* two tasks' first use at once: one makes it */
        if (!sublink_mutex)
            sublink_mutex = xSemaphoreCreateRecursiveMutex();
        xTaskResumeAll();
    }
    xSemaphoreTakeRecursive(sublink_mutex, portMAX_DELAY);
}

void sublink_unlock(void)
{
    if (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING || !sublink_mutex)
        return;
    xSemaphoreGiveRecursive(sublink_mutex);
}

/* The settings EEPROM (eeprom.c): a mutex, made at its first use; reads
 * from several tasks (radio.c's calibration, the console's "eeprom",
 * eebackup.c) one after the other, never mixed on the pins. */
static SemaphoreHandle_t eeprom_mutex;

void eeprom_lock(void)
{
    if (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING)
        return;
    if (!eeprom_mutex) {
        vTaskSuspendAll();
        if (!eeprom_mutex)
            eeprom_mutex = xSemaphoreCreateMutex();
        xTaskResumeAll();
    }
    xSemaphoreTake(eeprom_mutex, portMAX_DELAY);
}

void eeprom_unlock(void)
{
    if (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING || !eeprom_mutex)
        return;
    xSemaphoreGive(eeprom_mutex);
}
