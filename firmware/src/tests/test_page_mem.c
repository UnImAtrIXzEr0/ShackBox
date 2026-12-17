/* page_mem.c: a page's block taken from the counted heap when there is the
 * room, refused (0, logged, the malloc-failed hook never reached) when
 * there is not or the heap is cut up, and nothing kept over many
 * open-close rounds. */
#include <stdarg.h>
#include "rtos.h"
#include "log.h"
#include "../app/page_mem.c"

static int errors;                      /* LOGE lines */

void log_write(enum log_level level, const char *tag, const char *fmt, ...)
{
    (void)tag, (void)fmt;
    errors += level == LOG_ERROR;
}

/* the heap filled until @left bytes are free: the block that does it */
static void *fill_to(size_t left)
{
    return pvPortMalloc(xPortGetFreeHeapSize() - left);
}

static void test_room(void)
{
    size_t used = host_heap_used;
    uint8_t *p = page_mem_take(160000, "test");

    CHECK(p != 0);
    CHECK_EQ(host_heap_used, used + 160000);
    CHECK_EQ(errors, 0);
    p[0] = 1;                           /* all of it ours */
    p[159999] = 2;
    vPortFree(p);
    CHECK_EQ(host_heap_used, used);
}

/* the margin (HEAP_MARGIN) is left for the rest of the program: one byte
 * short of it and the block is refused before pvPortMalloc is asked */
static void test_no_room(void)
{
    size_t used = host_heap_used;
    void *f = fill_to(27648 + HEAP_MARGIN - 1), *p;

    p = page_mem_take(27648, "waterfall");
    CHECK(p == 0);
    CHECK_EQ(errors, 1);
    CHECK_EQ(host_heap_full, 0);
    vPortFree(f);
    f = fill_to(27648 + HEAP_MARGIN);
    p = page_mem_take(27648, "waterfall");
    CHECK(p != 0);
    CHECK_EQ(errors, 1);
    vPortFree(p);
    vPortFree(f);
    CHECK_EQ(host_heap_used, used);
}

/* room enough in all, but no one free block as big: refused */
static void test_cut_up(void)
{
    void *p;

    host_heap_largest = 100000;
    p = page_mem_take(158848, "audio");
    CHECK(p == 0);
    CHECK_EQ(errors, 2);
    CHECK_EQ(host_heap_full, 0);
    host_heap_largest = (size_t)-1;
    p = page_mem_take(158848, "audio");
    CHECK(p != 0);
    vPortFree(p);
}

/* opened and closed again and again, refused now and then: nothing kept */
static void test_cycles(void)
{
    size_t used = host_heap_used;
    int blocks = host_heap_blocks;

    for (int i = 0; i < 200; i++) {
        void *f = i % 7 == 3 ? fill_to(HEAP_MARGIN) : 0;
        void *p = page_mem_take(i & 1 ? 158848 : 27648, "cycle");

        CHECK((p == 0) == (f != 0));
        vPortFree(p);
        vPortFree(f);
        CHECK_EQ(host_heap_used, used);
        CHECK_EQ(host_heap_blocks, blocks);
    }
    CHECK_EQ(host_heap_full, 0);
}

int main(void)
{
    test_room();
    test_no_room();
    test_cut_up();
    test_cycles();
    return check_done("page_mem");
}
