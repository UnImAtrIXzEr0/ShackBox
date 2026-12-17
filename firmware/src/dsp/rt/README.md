# src/dsp/rt: ShackBox's own C runtime for the SHARC

The few pieces of C runtime the DSP program (src/dsp, the ADSP-21478) needs
besides its own code, written for ShackBox and MIT-licensed like it. They
replace the toolchain's runtime (github.com/va3bpf/sharc-toolchain's
`runtime/src/crt0_21478.s`, `start.c`, `libc/exit.c` and
`libgcc/divsi3.c`), which carries no licence.

| file       | gives                                                         |
|------------|---------------------------------------------------------------|
| crt0.s     | `___sharc_entry` (the kernel jumps here), the C stack (`___sharc_stack`, all of seg_stak) and a heap (`___sharc_heap`..`___sharc_heap_end`, seg_heap) |
| start.c    | `__sharc_start`: `exit(main())`                                |
| exit.c     | `exit`, `abort`, `atexit`, `__cxa_atexit`, `__dso_handle`, `__sharc_exit_status` |
| divsi3.c   | `__divsi3`, `__modsi3`, `__udivsi3`, `__umodsi3`: what g21k calls for `/` and `%` |
| rt.h       | their declarations                                            |

(In assembly every C name has one more underscore: `__divsi3` is
`___divsi3`.)

`tools/sharc/build_dsp.py --runtime ours` (or `SHACKBOX_SHARC_RT=ours`)
links with these: our crt0 first, the program, then start, exit and
divsi3, by the toolchain's linker ld21k directly, so nothing of the
toolchain's runtime/ (its crt0, the ctors table its sharc-cc driver writes,
its libc.a) goes in. A call to any other libc function then fails to link,
which is on purpose: today the program calls none. `--runtime toolchain`
builds the old way, for an A/B.

## Behaviour

- Start: MODE1 gets RND32 (IEEE single-precision floats) and loses TRUNC
  (so rounding is to nearest), ALUSAT, SSE, PEYEN (SISD), CBUFEN, BR0, BR8,
  BDCST1, BDCST9, SRCU and the secondary-register bits; the interrupt bits
  are left alone. All L registers 0; M5 = M13 = 0, M6 = M14 = 1,
  M7 = M15 = -1; I7 (the stack pointer) and I6 (the frame pointer) at the
  stack's top word. Nothing is zeroed: the boot kernel loads every data word,
  zeros included. Then `__sharc_start` with the compiler's call sequence.
- `exit(status)`: the atexit handlers, last registered first (32 at most,
  C's minimum); the status into `__sharc_exit_status`; then an IDLE loop
  forever. `abort()`: status 1, no handlers, the same loop.
- Divide: C's rules (the quotient truncated toward zero, `(a/b)*b + a%b ==
  a`). Where C has none: `x / 0` is -1 (0xFFFFFFFF unsigned) and `x % 0` is
  `x`; `INT_MIN / -1` is `INT_MIN` and `INT_MIN % -1` is 0. Shift and
  subtract, 32 steps: about 500 cycles a call, slower than the toolchain's
  (about 80); the program divides only in rf.c's `rf_gain`, once per RF gain
  word from the ARM.
- C only: no C++ static constructors are run.

## Written from

Analog Devices' documents and the C standard only. The toolchain's runtime
sources and objects were not read: of them only symbol names, section names
and sizes were looked at (to learn what the linker and the program expect),
and the sharc-cc driver's link command line (`bash -x`).

- *ADSP-21000 Family C Tools Manual*, Analog Devices, 3rd ed., July 1995
  (the manual of g21k, the compiler the toolchain is built from):
  ch. 3 Runtime Environment, 3.2.7 The Runtime Stack (I6 frame pointer, I7
  stack pointer, growing to lower addresses, seg_stak), 3.4.2 Type Float
  (IEEE single precision, rounded to nearest); ch. 4 Assembly Language
  Interface, 4.2.1.1 Special Purpose Registers, 4.2.1.2 Fixed Value
  Registers (the M and L registers), 4.2.1.3 Saving & Restoring Registers
  (scratch and preserved registers), 4.2.2.1 Where The Parameters Are (R4,
  R8, R12), 4.2.3.1 The Calling Protocol (CJUMP with the old frame pointer
  and the return address pushed in its delay slots; return by I12 =
  DM(-1, I6), JUMP (M14, I12) (DB) and RFRAME).
- *SHARC Processor Programming Reference*, rev 2.4, April 2013
  (82-000500-01): Appendix A, Table A-1 MODE1 Register Bit Descriptions
  and the Register Listing (MODE1 is 0 at reset); 3-37 Floating-Point
  Boundary Rounding Mode (RND32); 9-73 Type 25a (CJUMP, RFRAME); 4-120
  RFRAME Instruction.
- ISO C (C89 3.3.5 and 4.10.4; C99 6.5.5 and 7.20.4): `/` and `%`, `exit`,
  `atexit`, `abort`. The Itanium C++ ABI for `__cxa_atexit`'s arguments.

## Tests

- `src/tests/test_divsi3.c` (in `make -C src test`): divsi3.c itself on the
  PC against the host's `/` and `%` (hand-picked and extreme cases, every
  pair of 20 edge values, every pair in -300..300, 200,000 pairs with small
  divisors or dividends, 3,000,000 random pairs of every size) and the
  undefined cases above.
- `tools/sharc/test_rt_sim.py`: tools/sharc/rt_prog.c built with this
  runtime and run in the SHARC simulator (tools/sharc/upstream_sim.py): the
  start state at main, the compiled `/` and `%` on 1885 operand pairs,
  atexit order and the exit status. `--runtime toolchain` runs the same
  program with the toolchain's runtime for comparison; `--dsp A.dump
  B.dump` runs two builds of the DSP program and compares their peripheral
  writes.

Only the radio shows that the DSP boots, makes audio and decodes with it.
