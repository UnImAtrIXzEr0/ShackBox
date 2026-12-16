/* The host tests: TJpgDec's interface as LVGL 9.2's copy has it (only
 * what app/pic.c uses), for a test's own stand-in decoder
 * (tests/test_pic.c) */
#ifndef DEF_TJPGDEC
#define DEF_TJPGDEC

#include <stddef.h>
#include <stdint.h>

typedef enum {
    JDR_OK = 0, JDR_INTR, JDR_INP, JDR_MEM1, JDR_MEM2, JDR_PAR, JDR_FMT1, JDR_FMT2, JDR_FMT3
} JRESULT;

typedef struct {
    uint16_t left, right, top, bottom;
} JRECT;

typedef struct JDEC JDEC;
struct JDEC {
    uint16_t width, height;
    size_t (*infunc)(JDEC *, uint8_t *, size_t);
    void *device;
};

JRESULT jd_prepare(JDEC *jd, size_t (*infunc)(JDEC *, uint8_t *, size_t), void *pool, size_t sz_pool, void *dev);
JRESULT jd_decomp(JDEC *jd, int (*outfunc)(JDEC *, void *, JRECT *), uint8_t scale);

#endif
