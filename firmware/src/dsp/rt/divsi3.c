/* SPDX-License-Identifier: MIT
   Copyright (c) 2026 ShackBox contributors

   32-bit integer division for the SHARC. The SHARC has no integer divide
   instruction, so g21k calls these for / and % on int and unsigned int
   (___divsi3, ___modsi3, ___udivsi3, ___umodsi3 in assembly: a C name gets
   one more underscore there). The compiler calls them like any C function
   (arguments in R4 and R8, the result in R0, CJUMP and RFRAME), so they
   are written in C, and the host test (tests/test_divsi3.c) runs this very
   file on the PC.

   Written from the C standard's rules for / and % (C89 3.3.5, C99 6.5.5:
   the quotient is truncated toward zero, and (a/b)*b + a%b == a) by
   shift-and-subtract (restoring) long division, one quotient bit a step:
   32 steps whatever the operands.

   What C leaves undefined is defined here, so that it is the same every
   time:
   - divide by zero: x / 0 is -1 (0xFFFFFFFF unsigned) and x % 0 is x.
     Nothing traps: the SHARC has no divide exception.
   - INT_MIN / -1 wraps to INT_MIN, and INT_MIN % -1 is 0.

   No shift by a variable count, no multiply and no library call, so the
   compiler has nothing here to turn back into a call to these. */

#include "rt.h"

/* n / d, and n % d into *rem, unsigned; d == 0 gives 0xFFFFFFFF and n */
static unsigned int udivmod(unsigned int n, unsigned int d, unsigned int *rem)
{
  unsigned int q = 0, r = 0;
  int i;

  if (d == 0) {
    *rem = n;
    return 0xFFFFFFFFu;
  }
  for (i = 0; i < 32; i++) {
    /* the partial remainder takes the dividend's next bit, from the top.
       r cannot overflow: before step i (from 0) it holds at most i bits
       of the dividend's, so it is below 2^31 when shifted */
    r = (r << 1) | (n >> 31);
    n <<= 1;
    q <<= 1;
    if (r >= d) {
      r -= d;
      q |= 1;
    }
  }
  *rem = r;
  return q;
}

/* |x| as an unsigned int, right for INT_MIN too */
static unsigned int magnitude(int x)
{
  return x < 0 ? 0u - (unsigned int)x : (unsigned int)x;
}

unsigned int __udivsi3(unsigned int n, unsigned int d)
{
  unsigned int r;

  return udivmod(n, d, &r);
}

unsigned int __umodsi3(unsigned int n, unsigned int d)
{
  unsigned int r;

  udivmod(n, d, &r);
  return r;
}

int __divsi3(int a, int b)
{
  unsigned int q, r;

  if (b == 0)
    return -1;
  q = udivmod(magnitude(a), magnitude(b), &r);
  /* negative when the signs differ; the negation is unsigned and the
     conversion back wraps, as two's complement does */
  return (a < 0) != (b < 0) ? (int)(0u - q) : (int)q;
}

int __modsi3(int a, int b)
{
  unsigned int r;

  if (b == 0)
    return a;
  udivmod(magnitude(a), magnitude(b), &r);
  /* the remainder has the dividend's sign */
  return a < 0 ? (int)(0u - r) : (int)r;
}
