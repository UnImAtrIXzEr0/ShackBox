/* SPDX-License-Identifier: MIT
   Copyright (c) 2026 ShackBox contributors

   exit, abort, atexit and __cxa_atexit, from the C standard's description
   (C89 4.10.4, C99 7.20.4: atexit handlers are called in the reverse order
   of their registration, at least 32 can be registered; abort does not
   call them) and the Itanium C++ ABI's __cxa_atexit(fn, arg, dso).

   There is nothing to return to on the DSP: after the handlers exit
   stores its status in __sharc_exit_status (a simulator reads it) and
   halts in an IDLE loop. Interrupts are left as they are. */

#include "rt.h"

volatile int __sharc_exit_status;
void *__dso_handle = &__dso_handle;     /* any unique address will do */

static struct {
  void (*plain)(void);          /* from atexit */
  void (*with_arg)(void *);     /* from __cxa_atexit */
  void *arg;
} handlers[RT_ATEXIT_MAX];
static int nhandlers;

int atexit(void (*fn)(void))
{
  if (nhandlers >= RT_ATEXIT_MAX)
    return -1;
  handlers[nhandlers].plain = fn;
  handlers[nhandlers].with_arg = 0;
  handlers[nhandlers].arg = 0;
  nhandlers++;
  return 0;
}

int __cxa_atexit(void (*fn)(void *), void *arg, void *dso)
{
  (void)dso;
  if (nhandlers >= RT_ATEXIT_MAX)
    return -1;
  handlers[nhandlers].plain = 0;
  handlers[nhandlers].with_arg = fn;
  handlers[nhandlers].arg = arg;
  nhandlers++;
  return 0;
}

void exit(int status)
{
  /* one at a time from the top, so a handler that registers another
     (C leaves that undefined) still sees it run */
  while (nhandlers > 0) {
    nhandlers--;
    if (handlers[nhandlers].plain)
      handlers[nhandlers].plain();
    else if (handlers[nhandlers].with_arg)
      handlers[nhandlers].with_arg(handlers[nhandlers].arg);
  }
  __sharc_exit_status = status;
  for (;;)                      /* the loop in each: g21k knows exit and */
    asm("idle;");               /* abort never return, and warns if they */
}                               /* call something that might */

void abort(void)
{
  __sharc_exit_status = 1;
  for (;;)
    asm("idle;");
}
