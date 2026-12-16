/* SPDX-License-Identifier: MIT
   Copyright (c) 2026 ShackBox contributors

   The C side of the start: crt0.s (___sharc_entry) has set up the stack
   and the registers the compiler relies on and calls this. main's value
   goes to exit, as C's hosted start does (C99 5.1.2.2.3: returning from
   main is exit with its value). Our main never returns; if it did, exit
   would record the status and halt.

   C only: there are no C++ static constructors to run (the program is
   C, build_dsp.py compiles src/dsp/ *.c with sharc-cc). */

#include "rt.h"

void __sharc_start(void)
{
  exit(main());
}
