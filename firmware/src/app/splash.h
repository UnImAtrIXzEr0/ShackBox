/* The start screen (splash.c): \IC-705\SPLASH.BMP on the card, if it is
 * there, over everything for SPLASH_MS while the program starts, then
 * its memory given back. A 480 x 272 BMP, 16-bit (5-6-5 or 5-5-5) or
 * 24-bit, uncompressed, top or bottom row first (app/sstv_pic.h's
 * reader; tools/png2bmp.py makes one). SET > Display > Start screen OFF
 * (struct settings splash_off) leaves it out. Read into the heap (about
 * 260 KB, asked with heap_room first): no room, another size or not a
 * BMP the reader takes, and it is left out with a line in the log; no
 * file, nothing. A touch takes it away sooner. */
#ifndef APP_SPLASH_H
#define APP_SPLASH_H

#define SPLASH_NAME "SPLASH.BMP"
#define SPLASH_W    480
#define SPLASH_H    272
#define SPLASH_MS   2000
#define SPLASH_MAX_FILE (600 * 1024)    /* a bigger file is not one of these */

/* the remote task, once the card is open and the settings read */
void splash_load(void);
/* the gui task, every tenth: the picture shown once read, then taken
 * away and freed */
void splash_poll(void);

#endif
