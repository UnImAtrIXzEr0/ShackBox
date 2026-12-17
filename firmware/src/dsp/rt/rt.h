/* SPDX-License-Identifier: MIT
   Copyright (c) 2026 ShackBox contributors

   ShackBox's own C runtime for the SHARC program (src/dsp/rt, see
   README.md there): what crt0.s, start.c, exit.c and divsi3.c give the
   rest of the program and the linker. C names; in assembly each has one
   more underscore (exit is _exit, __sharc_start is ___sharc_start). */

#ifndef SHACKBOX_RT_H
#define SHACKBOX_RT_H

/* the program's own */
int main(void);

/* start.c: crt0.s calls it with the stack set up; runs main, then exit */
void __sharc_start(void);

/* exit.c */
#define RT_ATEXIT_MAX 32        /* C's minimum (C89 4.10.4.2) */
void exit(int status);          /* the handlers, last first; then halts */
void abort(void);               /* halts at once, status 1, no handlers */
int atexit(void (*fn)(void));   /* 0, or nonzero when the table is full */
int __cxa_atexit(void (*fn)(void *), void *arg, void *dso);
extern void *__dso_handle;
extern volatile int __sharc_exit_status;   /* exit's status, for a simulator */

/* divsi3.c: the compiler's calls for / and %. x / 0 is -1 (all ones),
   x % 0 is x; INT_MIN / -1 is INT_MIN */
int __divsi3(int a, int b);
int __modsi3(int a, int b);
unsigned int __udivsi3(unsigned int n, unsigned int d);
unsigned int __umodsi3(unsigned int n, unsigned int d);

#endif
