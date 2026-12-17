/* The screen simulator's tasks (FreeRTOS.h): noted, never run */
#ifndef SIM_TASK_H
#define SIM_TASK_H

#include "FreeRTOS.h"

BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, uint32_t words, void *arg,
                       UBaseType_t prio, TaskHandle_t *out);
void vTaskDelete(TaskHandle_t t);
void vTaskDelay(TickType_t ticks);      /* the clock moves on */
void vTaskSuspendAll(void);
BaseType_t xTaskResumeAll(void);       /* one thread: nothing to resume */
void vTaskStartScheduler(void);
TaskHandle_t xTaskGetCurrentTaskHandle(void);
UBaseType_t uxTaskGetNumberOfTasks(void);
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t t);
BaseType_t xTaskNotifyGive(TaskHandle_t t);
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t wait);

#endif
