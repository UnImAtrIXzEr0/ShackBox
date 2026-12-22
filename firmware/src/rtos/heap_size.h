/* The FreeRTOS heap's size, for FreeRTOSConfig.h and the host tests alike.
 *
 * 576 KB: on the radio (2026-12-16, then 512 KB) the BBS and HOME, which go
 * on running once opened, left 183696 bytes free, short of SSTV's task,
 * picture and margin (heap_room.h); 64 KB more lets SSTV open after them.
 * It comes out of .bss, which had about 128 KB to spare. */
#ifndef HEAP_SIZE_H
#define HEAP_SIZE_H
/* VOCODER_BACKEND=neo (docs/VOCODER_NEO.md) builds with 16 KB less: the
 * Makefile sets HEAP_BYTES itself there. */
#ifndef HEAP_BYTES
#define HEAP_BYTES (576 * 1024)
#endif
#endif
