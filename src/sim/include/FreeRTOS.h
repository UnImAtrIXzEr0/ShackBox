/* The screen simulator's FreeRTOS (docs/SIMULATOR.md): one thread, no
 * scheduler. The clock is the simulator's (sim_ms, 1 ms a tick), moved on
 * by the main loop and by vTaskDelay. Tasks are noted but never run: what
 * they would make (FT8 decodes, APRS packets) comes from sim/feeds.c. A
 * mutex is always free; a queue keeps nothing. Enough for the UI code and
 * the modules it calls, which take the same header on the radio. */
#ifndef FREERTOS_H
#define FREERTOS_H

#include <stddef.h>
#include <stdint.h>

typedef uint32_t TickType_t;
typedef uint32_t StackType_t;
typedef long BaseType_t;
typedef unsigned long UBaseType_t;
typedef void (*TaskFunction_t)(void *);
typedef struct sim_handle *TaskHandle_t;
typedef struct sim_handle *SemaphoreHandle_t;
typedef struct sim_handle *QueueHandle_t;

#define pdPASS                 1
#define pdFAIL                 0
#define pdTRUE                 1
#define pdFALSE                0
#define tskIDLE_PRIORITY       0
#define tskKERNEL_VERSION_NUMBER "V11.1.0"
#define portTICK_PERIOD_MS     1
#define configTICK_RATE_HZ     1000
#define portMAX_DELAY          0xFFFFFFFFu
#define pdMS_TO_TICKS(ms)      ((TickType_t)(ms))
#define portTASK_USES_FLOATING_POINT()
#define taskENTER_CRITICAL()
#define taskEXIT_CRITICAL()

extern uint32_t sim_ms;                 /* sim/sim_rtos.c */

static inline TickType_t xTaskGetTickCount(void)
{
    return sim_ms;
}

/* the heap: counted, HEAP_BYTES of it, as heap_4 on the radio */
void *pvPortMalloc(size_t n);
void vPortFree(void *p);
size_t xPortGetFreeHeapSize(void);

typedef struct {
    size_t xAvailableHeapSpaceInBytes;
    size_t xSizeOfLargestFreeBlockInBytes;
} HeapStats_t;
void vPortGetHeapStats(HeapStats_t *s);

void vAssertCalled(const char *file, int line);

#endif
