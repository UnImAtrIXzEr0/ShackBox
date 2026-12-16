/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 ShackBox contributors
 *
 * dsp/rt/divsi3.c, the SHARC's integer divide, run on the PC: the same
 * file the DSP build compiles, its functions renamed so that they cannot
 * meet the host's own. Checked against C's / and % (the host's, for
 * every case C defines), plus the cases C leaves undefined, as divsi3.c
 * documents them. tools/sharc/test_rt_sim.py runs it on the SHARC
 * simulator. */
#include "host.h"
#include <limits.h>

#define __divsi3 rt_divsi3
#define __modsi3 rt_modsi3
#define __udivsi3 rt_udivsi3
#define __umodsi3 rt_umodsi3
#define __sharc_start rt_sharc_start
#define __sharc_exit_status rt_sharc_exit_status
#define __dso_handle rt_dso_handle
#define __cxa_atexit rt_cxa_atexit
#define exit rt_exit
#define abort rt_abort
#define atexit rt_atexit
#define main rt_main
#include "../dsp/rt/divsi3.c"
#undef main

typedef char int_is_32_bits[sizeof(int) == 4 ? 1 : -1];

static unsigned int rng = 705;

/* xorshift32, then a random number of low bits kept, so that operands of
 * every size come up */
static unsigned int rand_operand(void)
{
    unsigned int bits;

    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    bits = rng % 32 + 1;
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return bits == 32 ? rng : rng & ((1u << bits) - 1);
}

/* the four against the host's / and % for a, b: the number that differ */
static int against_c(int a, int b)
{
    unsigned int ua = (unsigned int)a, ub = (unsigned int)b;
    int bad = 0;

    if (b == 0)
        return 0;
    if (!(a == INT_MIN && b == -1)) {
        bad += rt_divsi3(a, b) != a / b;
        bad += rt_modsi3(a, b) != a % b;
        /* and the identity C requires */
        bad += rt_divsi3(a, b) * b + rt_modsi3(a, b) != a;
    }
    bad += rt_udivsi3(ua, ub) != ua / ub;
    bad += rt_umodsi3(ua, ub) != ua % ub;
    return bad;
}

int main(void)
{
    static const int edge[] = {
        INT_MIN, INT_MIN + 1, -0x40000000, -65536, -256, -7, -3, -2, -1, 0, 1, 2, 3, 7,
        255, 256, 65535, 0x40000000, INT_MAX - 1, INT_MAX,
    };
    const int n_edge = (int)(sizeof edge / sizeof edge[0]);
    int i, j, a, b, bad;
    long k;

    /* the plain cases, by hand */
    CHECK_EQ(rt_divsi3(7, 2), 3);
    CHECK_EQ(rt_modsi3(7, 2), 1);
    CHECK_EQ(rt_divsi3(-7, 2), -3);             /* toward zero, not down */
    CHECK_EQ(rt_modsi3(-7, 2), -1);             /* the dividend's sign */
    CHECK_EQ(rt_divsi3(7, -2), -3);
    CHECK_EQ(rt_modsi3(7, -2), 1);
    CHECK_EQ(rt_divsi3(-7, -2), 3);
    CHECK_EQ(rt_modsi3(-7, -2), -1);
    CHECK_EQ(rt_udivsi3(7u, 2u), 3u);
    CHECK_EQ(rt_umodsi3(7u, 2u), 1u);

    /* the extremes */
    CHECK_EQ(rt_divsi3(INT_MIN, 1), INT_MIN);
    CHECK_EQ(rt_divsi3(INT_MIN, 2), INT_MIN / 2);
    CHECK_EQ(rt_divsi3(INT_MIN, INT_MIN), 1);
    CHECK_EQ(rt_divsi3(INT_MAX, INT_MIN), 0);
    CHECK_EQ(rt_modsi3(INT_MAX, INT_MIN), INT_MAX);
    CHECK_EQ(rt_divsi3(INT_MIN, INT_MAX), -1);
    CHECK_EQ(rt_modsi3(INT_MIN, INT_MAX), -1);
    CHECK_EQ(rt_udivsi3(0xFFFFFFFFu, 1u), 0xFFFFFFFFu);
    CHECK_EQ(rt_udivsi3(0xFFFFFFFFu, 0x80000000u), 1u);
    CHECK_EQ(rt_umodsi3(0xFFFFFFFFu, 0x80000000u), 0x7FFFFFFFu);
    CHECK_EQ(rt_udivsi3(0x80000000u, 0xFFFFFFFFu), 0u);
    /* divisors at and above 2^31 */
    CHECK_EQ(rt_udivsi3(0xFFFFFFFFu, 0xFFFFFFFEu), 1u);
    CHECK_EQ(rt_umodsi3(0xFFFFFFFFu, 0xFFFFFFFEu), 1u);
    CHECK_EQ(rt_udivsi3(0xFFFFFFFEu, 0xFFFFFFFFu), 0u);
    CHECK_EQ(rt_umodsi3(0xFFFFFFFEu, 0xFFFFFFFFu), 0xFFFFFFFEu);
    CHECK_EQ(rt_udivsi3(0xFFFFFFFFu, 0x80000001u), 1u);
    CHECK_EQ(rt_umodsi3(0xFFFFFFFFu, 0x80000001u), 0x7FFFFFFEu);

    /* what C leaves undefined, as divsi3.c defines it */
    CHECK_EQ(rt_divsi3(INT_MIN, -1), INT_MIN);  /* wraps */
    CHECK_EQ(rt_modsi3(INT_MIN, -1), 0);
    CHECK_EQ(rt_divsi3(5, 0), -1);              /* divide by zero */
    CHECK_EQ(rt_divsi3(-5, 0), -1);
    CHECK_EQ(rt_divsi3(0, 0), -1);
    CHECK_EQ(rt_divsi3(INT_MIN, 0), -1);
    CHECK_EQ(rt_modsi3(5, 0), 5);
    CHECK_EQ(rt_modsi3(-5, 0), -5);
    CHECK_EQ(rt_modsi3(INT_MIN, 0), INT_MIN);
    CHECK_EQ(rt_udivsi3(5u, 0u), 0xFFFFFFFFu);
    CHECK_EQ(rt_udivsi3(0u, 0u), 0xFFFFFFFFu);
    CHECK_EQ(rt_umodsi3(5u, 0u), 5u);
    CHECK_EQ(rt_umodsi3(0xFFFFFFFFu, 0u), 0xFFFFFFFFu);

    /* every pair of the edge values */
    bad = 0;
    for (i = 0; i < n_edge; i++)
        for (j = 0; j < n_edge; j++)
            bad += against_c(edge[i], edge[j]);
    CHECK_EQ(bad, 0);

    /* every pair of small numbers, both signs */
    bad = 0;
    for (a = -300; a <= 300; a++)
        for (b = -300; b <= 300; b++)
            bad += against_c(a, b);
    CHECK_EQ(bad, 0);

    /* small divisors against every size of dividend, and the reverse */
    bad = 0;
    for (k = 0; k < 200000; k++) {
        a = (int)rand_operand();
        b = (int)(k % 64) - 32;
        bad += against_c(a, b) + against_c(b, a);
    }
    CHECK_EQ(bad, 0);

    /* random pairs of every size */
    bad = 0;
    for (k = 0; k < 3000000; k++) {
        a = (int)rand_operand();
        b = (int)rand_operand();
        bad += against_c(a, b);
    }
    CHECK_EQ(bad, 0);

    return check_done("test_divsi3");
}
