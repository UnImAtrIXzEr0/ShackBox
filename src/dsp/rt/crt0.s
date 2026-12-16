! SPDX-License-Identifier: MIT
! Copyright (c) 2026 ShackBox contributors
!
! ___sharc_entry: where the boot kernel (src/dsp/kernel.s) jumps once the
! program is loaded (sharc_boot.py takes the entry from this symbol). It
! sets up what the C compiler takes for granted and calls __sharc_start
! (start.c), which runs main.
!
! Written from Analog Devices documents only (see src/dsp/rt/README.md):
! - ADSP-21000 Family C Tools Manual (3rd ed., 1995), ch. 3 Runtime
!   Environment, 3.2.7 The Runtime Stack (I7 the stack pointer, I6 the
!   frame pointer, the stack grows from high memory to low; seg_stak), and
!   ch. 4 Assembly Language Interface, 4.2.1.1 (I7 points to the next
!   empty word), 4.2.1.2 Fixed Value Registers (M5 = M13 = 0, M6 = M14 = 1,
!   M7 = M15 = -1, all L registers 0), 4.2.3.1 The Calling Protocol (CJUMP
!   with the old frame and the return address pushed in its two delay
!   slots).
! - SHARC Processor Programming Reference rev 2.4 (82-000500-01), Table
!   A-1 MODE1 bits and the Register Listing (MODE1 is 0 at reset), 3-37
!   Floating-Point Boundary Rounding Mode (RND32 = 1: IEEE single
!   precision floats, as the C Tools Manual 3.4.2 says float is),
!   Type 25a (CJUMP, RFRAME).
!
! At entry the kernel has left IMASK and IRPTL at 0 (no interrupts) and
! MODE1 as the boot ROM left it. Data and the stack were already filled by
! the loader, zeros included, so nothing is cleared here.
!
! STACK_WORDS and HEAP_WORDS come from build_dsp.py (-D); they must match
! the lengths of seg_stak and seg_heap in src/dsp/ic705.ach.

#ifndef STACK_WORDS
#define STACK_WORDS 0xF00
#endif
#ifndef HEAP_WORDS
#define HEAP_WORDS 0x10
#endif

.segment /pm seg_pmco;

.global ___sharc_entry;
.extern ___sharc_start;

___sharc_entry:
        ! MODE1: IEEE 32-bit float rounding (RND32, bit 16) on; off:
        ! bit-reverse BR8 BR0 (0, 1), SRCU (2), the secondary registers
        ! SRD1H SRD1L SRD2H SRD2L SRRFH (3..7) and SRRFL (10), ALUSAT (13),
        ! SSE (14), TRUNC (15, so round to nearest), PEYEN (21, so SISD),
        ! BDCST1 BDCST9 (22, 23), CBUFEN (24). Interrupt bits left alone.
        BIT CLR MODE1 0x1E0E4FF;
        BIT SET MODE1 0x10000;
        NOP;                    ! a mode change takes effect a cycle late

        ! no circular buffers: every L register 0
        L0 = 0;  L1 = 0;  L2 = 0;  L3 = 0;
        L4 = 0;  L5 = 0;  L6 = 0;  L7 = 0;
        L8 = 0;  L9 = 0;  L10 = 0; L11 = 0;
        L12 = 0; L13 = 0; L14 = 0; L15 = 0;

        ! the fixed modify registers
        M5 = 0;  M6 = 1;  M7 = -1;
        M13 = 0; M14 = 1; M15 = -1;

        ! the stack: I7 at its top word (the next empty one), I6 the same
        I7 = ___sharc_stack + STACK_WORDS - 1;
        I6 = I7;

        ! __sharc_start(), with the compiler calling sequence
        CJUMP ___sharc_start (DB);
        DM(I7,M7) = R2;
        DM(I7,M7) = PC;

        ! it never comes back (exit halts); if it did, stop here
rt_halt:
        IDLE;
        JUMP rt_halt;

.endseg;

! the C stack, the whole of seg_stak
.segment /dm seg_stak;
.global ___sharc_stack;
.var ___sharc_stack[STACK_WORDS];
.endseg;

! a heap for a malloc: nothing here uses one, but seg_heap is in the
! memory map; ___sharc_heap is its first word, ___sharc_heap_end its last
.segment /dm seg_heap;
.global ___sharc_heap;
.global ___sharc_heap_end;
.var ___sharc_heap[HEAP_WORDS - 1];
.var ___sharc_heap_end;
.endseg;
