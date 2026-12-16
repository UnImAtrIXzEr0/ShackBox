/* SPDX-License-Identifier: MIT
   Copyright (c) 2026 ShackBox contributors

   A SHARC test program for the C runtime (src/dsp/rt), run in the
   simulator by tools/sharc/test_rt_sim.py: that script writes n_tests
   operand pairs into in_a and in_b, runs the program from ___sharc_entry
   and reads back what the compiled / and % gave (so through ___divsi3,
   ___modsi3, ___udivsi3 and ___umodsi3, called the way g21k calls them).

   main also registers two atexit handlers and returns 7: exit must run
   them last first (order[] = 2, 1) and leave 7 in __sharc_exit_status. */

#define MAX_TESTS 2048

volatile int n_tests;
volatile int in_a[MAX_TESTS], in_b[MAX_TESTS];
volatile int out_q[MAX_TESTS], out_r[MAX_TESTS];
volatile unsigned int out_uq[MAX_TESTS], out_ur[MAX_TESTS];
volatile int order[4], n_order;
volatile int main_ran;

int atexit(void (*fn)(void));

static void first(void)
{
  order[n_order++] = 1;
}

static void second(void)
{
  order[n_order++] = 2;
}

int main(void)
{
  int i, a, b;
  unsigned int ua, ub;

  main_ran = 1;
  atexit(first);
  atexit(second);
  for (i = 0; i < n_tests && i < MAX_TESTS; i++) {
    a = in_a[i];
    b = in_b[i];
    out_q[i] = a / b;
    out_r[i] = a % b;
    ua = (unsigned int)a;
    ub = (unsigned int)b;
    out_uq[i] = ua / ub;
    out_ur[i] = ua % ub;
  }
  return 7;
}
