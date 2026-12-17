/* A page's buffers from the FreeRTOS heap while it is open (page_mem.c).
 *
 * Only one page is open at a time, so what a page draws into (its
 * waterfall's and scopes' pixels, its scratch copies of the audio) need
 * not sit in .bss all the time: the page takes it when it opens and gives
 * it back (vPortFree) when it closes. The heap is sized for the largest
 * page (SSTV's picture, heap_size.h), so these fit wherever that does.
 *
 * page_mem_take asks heap_room() first (heap_room.h): the malloc-failed
 * hook stops the program, so a page never allocates without the room.
 * Refused, it returns 0 and logs it; the page says HEAP_NO_ROOM, or goes
 * on without what the block was for, and the radio keeps running. */
#ifndef PAGE_MEM_H
#define PAGE_MEM_H

#include <stddef.h>

/* @n bytes for @what (the log's name for it), or 0 if the heap has not
 * the room; give it back with vPortFree */
void *page_mem_take(size_t n, const char *what);

#endif
