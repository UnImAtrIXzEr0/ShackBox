/*
 * The few C library calls mbelib-neo and pffft-neo make beyond libm, for the radio's -nostdlib image
 * (VOCODER_BACKEND=neo, Makefile; voc_neo.c):
 *
 *   malloc, calloc, free: FreeRTOS's heap (heap_4). The library allocates its encoders and FFT plans once
 *     (voc_neo.c keeps them), so this is not on the per-frame path;
 *   printf, fprintf, fputc, fwrite: only in its debugging print helpers, which nothing here calls; they print
 *     nothing;
 *   __errno: libm's error number (the library is built -fno-math-errno and never reads it);
 *   _impure_ptr: newlib's stdio table, which those print helpers name for stderr.
 */
#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"

void *malloc(size_t n)
{
    return pvPortMalloc(n);
}

void free(void *p)
{
    if (p)
        vPortFree(p);
}

void *calloc(size_t n, size_t size)
{
    size_t total = n * size;
    unsigned char *p;

    if (size && total / size != n)
        return 0;
    p = pvPortMalloc(total);
    if (p)
        for (size_t i = 0; i < total; i++)
            p[i] = 0;
    return p;
}

int printf(const char *fmt, ...)
{
    (void)fmt;
    return 0;
}

int fprintf(void *f, const char *fmt, ...)
{
    (void)f;
    (void)fmt;
    return 0;
}

int fputc(int c, void *f)
{
    (void)f;
    return c;
}

size_t fwrite(const void *p, size_t size, size_t n, void *f)
{
    (void)p;
    (void)size;
    (void)f;
    return n;
}

static int neo_errno;

int *__errno(void)
{
    return &neo_errno;
}

/* newlib's struct _reent *, read only by the print helpers above to name stderr */
static uint32_t neo_impure[64];
void *_impure_ptr = neo_impure;

void __assert_func(const char *file, int line, const char *func, const char *expr)
{
    (void)file;
    (void)line;
    (void)func;
    (void)expr;
    for (;;) {
    }
}
