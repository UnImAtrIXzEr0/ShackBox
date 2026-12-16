/* Room in the FreeRTOS heap (heap_4), asked before a page takes from it.
 * With the malloc-failed hook (hooks.c) a pvPortMalloc or xTaskCreate that
 * fails stops the program, so whatever a page opens (a task, a picture)
 * asks heap_room() first and, if there is not the room, says HEAP_NO_ROOM
 * on the page instead.
 *
 * The room: the block fits in the heap's largest free block (the heap may
 * be cut up), and HEAP_MARGIN is left free after it for the rest of the
 * program (the Wi-Fi's, the card's and the timers' blocks). Not a promise:
 * another task may take some between the question and the allocation,
 * the margin is for that. */
#ifndef HEAP_ROOM_H
#define HEAP_ROOM_H

#include <stddef.h>
#include "FreeRTOS.h"

#define HEAP_MARGIN (32 * 1024)
/* a task with @words of stack: its stack and its TCB, a block each */
#define HEAP_TASK(words) ((size_t)(words) * sizeof(StackType_t) + 512)
/* what a page says when it is refused (closing it lets a task that is
 * ending give its stack back) */
#define HEAP_NO_ROOM "Not enough memory: close the page, try again"

static inline int heap_room(size_t n)
{
    HeapStats_t s;

    if (xPortGetFreeHeapSize() < n + HEAP_MARGIN)
        return 0;
    vPortGetHeapStats(&s);
    return s.xSizeOfLargestFreeBlockInBytes >= n + 64;     /* heap_4's header and alignment */
}

#endif
