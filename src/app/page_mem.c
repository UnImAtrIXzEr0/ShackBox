/* A page's buffers from the heap: see page_mem.h */
#include "FreeRTOS.h"
#include "heap_room.h"
#include "log.h"
#include "page_mem.h"

#undef LOG_TAG
#define LOG_TAG "page"

void *page_mem_take(size_t n, const char *what)
{
    size_t before = xPortGetFreeHeapSize();
    void *p;

    if (!heap_room(n) || !(p = pvPortMalloc(n))) {
        LOGE("%s: no room for %u bytes (%u free)", what, (unsigned)n, (unsigned)before);
        return 0;
    }
    LOGI("%s: %u bytes from the heap, %u free after", what, (unsigned)n, (unsigned)xPortGetFreeHeapSize());
    return p;
}
