/* The host tests' FreeRTOS for a module with a task of its own (wspr_rx.c,
 * dig_rx.c and the like): include it first, then the module's .c.
 *
 * The heap: pvPortMalloc and vPortFree count the blocks and bytes taken,
 * HOST_HEAP of them, as configTOTAL_HEAP_SIZE; one past it is the
 * malloc-failed hook's case (host_heap_full counts it, 0 is returned, as
 * the radio stops there). A test may shrink the heap's largest block
 * (host_heap_largest), as a fragmented heap has it.
 *
 * Tasks: each a coroutine (ucontext) on a host stack of its own; its
 * FreeRTOS stack and TCB taken from the counted heap as xTaskCreate does.
 * host_tasks_run(n) runs each live task to its next vTaskDelay, n times
 * over; vTaskDelete(0) ends the one running, its blocks given back. */
#ifndef HOST_RTOS_H
#define HOST_RTOS_H

#include <stddef.h>
#include <stdlib.h>
#include <ucontext.h>
#include "FreeRTOS.h"
#include "host.h"

typedef uint32_t StackType_t;
typedef long BaseType_t;
typedef unsigned long UBaseType_t;
typedef void (*TaskFunction_t)(void *);
typedef struct host_task *TaskHandle_t;
typedef struct host_sem *SemaphoreHandle_t;

#define pdPASS                 1
#define pdFAIL                 0
#define pdTRUE                 1
#define pdFALSE                0
#define tskIDLE_PRIORITY       0
#define portTICK_PERIOD_MS     1
#define configTICK_RATE_HZ     1000
#define portMAX_DELAY          0xFFFFFFFFu
#define portTASK_USES_FLOATING_POINT()
#define uxTaskGetStackHighWaterMark(t) 100u

/* ------------------------------------------------------------ the heap */

#include "heap_size.h"
#define HOST_HEAP HEAP_BYTES

static size_t host_heap_used;           /* bytes taken */
static int host_heap_blocks;            /* blocks taken */
static int host_heap_full;              /* the malloc-failed hook's calls */
static size_t host_heap_largest = (size_t)-1;   /* the largest free block, if smaller than all */

struct host_block {
    size_t n;
    long long align;
};

static inline void *pvPortMalloc(size_t n)
{
    struct host_block *b;

    if (n > HOST_HEAP - host_heap_used || n > host_heap_largest || !(b = malloc(sizeof *b + n))) {
        host_heap_full++;
        return 0;
    }
    b->n = n;
    host_heap_used += n;
    host_heap_blocks++;
    return b + 1;
}

static inline void vPortFree(void *p)
{
    struct host_block *b = (struct host_block *)p - 1;

    if (!p)
        return;
    host_heap_used -= b->n;
    host_heap_blocks--;
    free(b);
}

static inline size_t xPortGetFreeHeapSize(void)
{
    return HOST_HEAP - host_heap_used;
}

typedef struct {
    size_t xAvailableHeapSpaceInBytes;
    size_t xSizeOfLargestFreeBlockInBytes;
} HeapStats_t;

static inline void vPortGetHeapStats(HeapStats_t *s)
{
    s->xAvailableHeapSpaceInBytes = xPortGetFreeHeapSize();
    s->xSizeOfLargestFreeBlockInBytes = s->xAvailableHeapSpaceInBytes < host_heap_largest
                                        ? s->xAvailableHeapSpaceInBytes : host_heap_largest;
}

/* -------------------------------------------------------------- tasks */

#define HOST_TASKS 8
#define HOST_STACK (256 * 1024)         /* the host's stack for each */

struct host_task {
    ucontext_t ctx;
    TaskFunction_t fn;
    void *arg, *stack, *host_stack;
    int dead;
};

static struct host_task *host_task_list[HOST_TASKS];
static struct host_task *host_cur;
static ucontext_t host_main;
static int host_tasks_made;             /* xTaskCreate's, all told */

static inline void host_task_start(void)
{
    host_cur->fn(host_cur->arg);
    abort();                            /* a FreeRTOS task never returns */
}

static inline BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, uint32_t words, void *arg,
                                     UBaseType_t prio, TaskHandle_t *out)
{
    struct host_task *t;
    void *stack;
    int i;

    (void)name, (void)prio;
    for (i = 0; i < HOST_TASKS && host_task_list[i]; i++)
        ;
    if (i == HOST_TASKS)
        abort();
    if (!(stack = pvPortMalloc(words * sizeof(StackType_t))))
        return -1;                      /* errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY */
    if (!(t = pvPortMalloc(sizeof *t))) {
        vPortFree(stack);
        return -1;
    }
    *t = (struct host_task){ 0 };
    t->fn = fn;
    t->arg = arg;
    t->stack = stack;
    if (!(t->host_stack = malloc(HOST_STACK)))
        abort();
    getcontext(&t->ctx);
    t->ctx.uc_stack.ss_sp = t->host_stack;
    t->ctx.uc_stack.ss_size = HOST_STACK;
    t->ctx.uc_link = 0;
    makecontext(&t->ctx, host_task_start, 0);
    host_task_list[i] = t;
    host_tasks_made++;
    if (out)
        *out = t;
    return pdPASS;
}

/* the task's blocks back (the one running: once it is off its host stack) */
static inline void host_task_free(struct host_task *t)
{
    for (int i = 0; i < HOST_TASKS; i++)
        if (host_task_list[i] == t)
            host_task_list[i] = 0;
    free(t->host_stack);
    vPortFree(t->stack);
    vPortFree(t);
}

static inline void vTaskDelete(TaskHandle_t h)
{
    struct host_task *t = h ? h : host_cur;

    if (t != host_cur) {
        host_task_free(t);
        return;
    }
    t->dead = 1;
    swapcontext(&t->ctx, &host_main);   /* never back */
    abort();
}

static inline void vTaskDelay(TickType_t ticks)
{
    host_rtos_ticks += ticks;
    if (host_cur)
        swapcontext(&host_cur->ctx, &host_main);
}

/* each live task @n times to its next vTaskDelay (or its end); the tasks left */
static inline int host_tasks_run(int n)
{
    int live = 0;

    while (n-- > 0)
        for (int i = 0; i < HOST_TASKS; i++) {
            struct host_task *t = host_task_list[i];

            if (!t)
                continue;
            host_cur = t;
            swapcontext(&host_main, &t->ctx);
            host_cur = 0;
            if (t->dead)
                host_task_free(t);
        }
    for (int i = 0; i < HOST_TASKS; i++)
        live += host_task_list[i] != 0;
    return live;
}

/* --------------------------------------------------------- semaphores */

struct host_sem {
    int taken;
};

static inline SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    SemaphoreHandle_t s = pvPortMalloc(sizeof *s);

    if (s)
        s->taken = 0;
    return s;
}

static inline void vSemaphoreDelete(SemaphoreHandle_t s)
{
    vPortFree(s);
}

static inline BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t wait)
{
    (void)wait;
    if (s->taken)
        return pdFALSE;
    s->taken = 1;
    return pdTRUE;
}

static inline BaseType_t xSemaphoreGive(SemaphoreHandle_t s)
{
    s->taken = 0;
    return pdTRUE;
}

#endif
